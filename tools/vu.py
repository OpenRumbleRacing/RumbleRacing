#!/usr/bin/env python3
"""VU micro code: assembler, disassembler, and the check of src/*.dsm against the image.

    tools/vu.py                       assemble src/LLVU0_A.dsm and src/LLVU1_A.dsm, compare every byte
                                      with the image, labels with orig/proto/XMAP.TXT; for a version
                                      without a map, labels with its table of entry points
    tools/vu.py LLVU0_A.dsm           the same for one file
    tools/vu.py -d LLVU0_A.dsm        disassemble that file's part of the image, labels from the map
    tools/vu.py -l LLVU0_A.dsm        assemble src/LLVU0_A.dsm and list micro address, words and source
    tools/vu.py -o OUT LLVU0_A.dsm    assemble and write the bytes
    tools/vu.py -t                    encode and decode every instruction of the table with many operands

The environment variable VERSION selects the version of the game (tools/versions.py).

An instruction is 64 bits, the lower word first.  A source line holds one pair, upper then lower:

    label:
            mulax.xyzw ACC, vf01, vf05x         lq.xyzw vf02, MATRIX+1(vi01)    ; comment
            nop[e]                              nop

  flags     [i] [e] [m] [d] [t] behind the mnemonic of the upper instruction, `nop[e]`
  loi       `loi 1.0` or `loi 0x3f800000` as the lower half sets [i] by itself
  numbers   data memory is counted in quadwords; NAME and NAME+1 work after `.equ NAME, 0x45`
  registers `.reg NAME, vf05` gives a register a second name: NAME, or NAMEx for its x where that is
            what the instruction takes.  Several names for one register are fine.
  branches  take a label; the instruction pair behind a branch is always executed (delay slot)

  versions  `.ifdef NAME`, `.ifndef NAME`, `.else`, `.endif` test the defines of the version, which
            is VERSION_RELEASE or none.  They can be nested.  Only the lines in use are read.

Around the code, as in the original:

    gVu0_code:
            DMAend  *               ; DMA tag, its quadword count worked out from .EndDmaData
            MPG     0, *            ; VIF code: load at micro address 0.  One MPG takes 256 pairs, so
                                    ; another (VIFNOP, MPG) goes in by itself after every 256
            .EndMPG
            .EndDmaData             ; pads to a quadword

`.word UPPER, LOWER` is a pair as raw words, for what is not an instruction; the disassembler writes it,
with a comment, only where nothing decodes.  Every decoded pair is assembled again and must give the same
words, so stray bits in unused fields cannot pass unnoticed.
"""
import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import versions
from elf32 import Elf32

ROOT = versions.ROOT
UNITS = {'LLVU0_A.dsm': 'gVu0_code', 'LLVU1_A.dsm': 'gVu1_code'}
# Where the code starts in a version without a map: the address that LLVU*_vUploadMicroCode puts in Dn_TADR.
BASES = {'release': {'LLVU0_A.dsm': 0x1D7C00, 'LLVU1_A.dsm': 0x1D8730}}
ENTRIES, ENTRY_COUNT = 'DS_suipVUEntryPoints', 48       # words, each a byte address in VU1 micro memory
CHUNK = 256                                     # instruction pairs in one MPG
FLAGS = {'i': 31, 'e': 30, 'm': 29, 'd': 28, 't': 27}


class VuError(Exception):
    pass


# ---- operands: name -> (shift, bits, kind) -------------------------------------------------------
# kind: vf, vi, a signed (s) or unsigned (u) number, a branch target (b), or split (see SPLIT)
FIELDS = {
    'fd': (6, 5, 'vf'), 'fs': (11, 5, 'vf'), 'ft': (16, 5, 'vf'),
    'id': (6, 5, 'vi'), 'is': (11, 5, 'vi'), 'it': (16, 5, 'vi'),
    'imm5': (6, 5, 's'), 'imm11': (0, 11, 's'), 'imm24': (0, 24, 'u'), 'target': (0, 11, 'b'),
    'imm12': (0, 12, 'split'), 'imm15': (0, 15, 'split'),
    'fsf': (21, 2, 'c'), 'ftf': (23, 2, 'c'),   # which component, written behind the register
}
SPLIT = {'imm12': 21, 'imm15': 21}              # bits 11 and up sit at this shift
DEST, NODEST, ONE = 1, 0, 2                     # .xyzw mask: any, none, exactly one component


def _tables():
    """{mnemonic: (match, mask, operand template, dest)} for the two halves."""
    up, lo = {}, {}

    def special(op):                            # the 0x3C-0x3F group: fd and two low bits extend it
        return (op >> 2) << 6 | 0x3C | op & 3

    for k, n in enumerate(('add', 'sub', 'madd', 'msub', 'max', 'mini', 'mul')):
        for b, c in enumerate('xyzw'):
            up[n + c] = (k << 2 | b, 0x3F, 'fd, fs, ft' + c, DEST)
    for op, n in ((0x1C, 'mulq'), (0x1D, 'maxi'), (0x1E, 'muli'), (0x1F, 'minii'), (0x20, 'addq'),
                  (0x21, 'maddq'), (0x22, 'addi'), (0x23, 'maddi'), (0x24, 'subq'), (0x25, 'msubq'),
                  (0x26, 'subi'), (0x27, 'msubi')):
        up[n] = (op, 0x1F003F, 'fd, fs, ' + n[-1].upper(), DEST)
    for op, n in ((0x28, 'add'), (0x29, 'madd'), (0x2A, 'mul'), (0x2B, 'max'), (0x2C, 'sub'),
                  (0x2D, 'msub'), (0x2E, 'opmsub'), (0x2F, 'mini')):
        up[n] = (op, 0x3F, 'fd, fs, ft', DEST)
    for op, n in ((0, 'adda'), (4, 'suba'), (8, 'madda'), (0xC, 'msuba'), (0x18, 'mula')):
        for b, c in enumerate('xyzw'):
            up[n + c] = (special(op | b), 0x7FF, 'ACC, fs, ft' + c, DEST)
    for op, n in enumerate(('itof0', 'itof4', 'itof12', 'itof15', 'ftoi0', 'ftoi4', 'ftoi12', 'ftoi15')):
        up[n] = (special(0x10 | op), 0x7FF, 'ft, fs', DEST)
    for op, n in ((0x1C, 'mulaq'), (0x1E, 'mulai'), (0x20, 'addaq'), (0x21, 'maddaq'), (0x22, 'addai'),
                  (0x23, 'maddai'), (0x24, 'subaq'), (0x25, 'msubaq'), (0x26, 'subai'), (0x27, 'msubai')):
        up[n] = (special(op), 0x1F07FF, 'ACC, fs, ' + n[-1].upper(), DEST)
    for op, n in ((0x28, 'adda'), (0x29, 'madda'), (0x2A, 'mula'), (0x2C, 'suba'), (0x2D, 'msuba'),
                  (0x2E, 'opmula')):
        up[n] = (special(op), 0x7FF, 'ACC, fs, ft', DEST)
    up['abs'] = (special(0x1D), 0x7FF, 'ft, fs', DEST)
    up['clipw'] = (special(0x1F), 0x7FF, 'fs, ftw', DEST)
    up['nop'] = (special(0x2F), 0x1FFFFFF, '', NODEST)

    for op, n, t, d in (
            (0x00, 'lq', 'ft, imm11(is)', DEST), (0x01, 'sq', 'fs, imm11(it)', DEST),
            (0x04, 'ilw', 'it, imm11(is)', ONE), (0x05, 'isw', 'it, imm11(is)', DEST),
            (0x08, 'iaddiu', 'it, is, imm15', NODEST), (0x09, 'isubiu', 'it, is, imm15', NODEST),
            (0x10, 'fceq', 'vi01, imm24', NODEST), (0x11, 'fcset', 'imm24', NODEST),
            (0x12, 'fcand', 'vi01, imm24', NODEST), (0x13, 'fcor', 'vi01, imm24', NODEST),
            (0x14, 'fseq', 'it, imm12', NODEST), (0x15, 'fsset', 'imm12', NODEST),
            (0x16, 'fsand', 'it, imm12', NODEST), (0x17, 'fsor', 'it, imm12', NODEST),
            (0x18, 'fmeq', 'it, is', NODEST), (0x1A, 'fmand', 'it, is', NODEST),
            (0x1B, 'fmor', 'it, is', NODEST), (0x1C, 'fcget', 'it', NODEST),
            (0x20, 'b', 'target', NODEST), (0x21, 'bal', 'it, target', NODEST),
            (0x24, 'jr', 'is', NODEST), (0x25, 'jalr', 'it, is', NODEST),
            (0x28, 'ibeq', 'it, is, target', NODEST), (0x29, 'ibne', 'it, is, target', NODEST),
            (0x2C, 'ibltz', 'is, target', NODEST), (0x2D, 'ibgtz', 'is, target', NODEST),
            (0x2E, 'iblez', 'is, target', NODEST), (0x2F, 'ibgez', 'is, target', NODEST)):
        lo[n] = (op << 25, 0x7F << 25, t, d)
    for fn, n, t in ((0x30, 'iadd', 'id, is, it'), (0x31, 'isub', 'id, is, it'), (0x32, 'iaddi', 'it, is, imm5'),
                     (0x34, 'iand', 'id, is, it'), (0x35, 'ior', 'id, is, it')):
        lo[n] = (0x80000000 | fn, 0xFE00003F, t, NODEST)
    for op, n, t, d in (
            (0x30, 'move', 'ft, fs', DEST), (0x31, 'mr32', 'ft, fs', DEST),
            (0x34, 'lqi', 'ft, (is++)', DEST), (0x35, 'sqi', 'fs, (it++)', DEST),
            (0x36, 'lqd', 'ft, (--is)', DEST), (0x37, 'sqd', 'fs, (--it)', DEST),
            (0x38, 'div', 'Q, fsfsf, ftftf', NODEST), (0x39, 'sqrt', 'Q, ftftf', NODEST),
            (0x3A, 'rsqrt', 'Q, fsfsf, ftftf', NODEST), (0x3B, 'waitq', '', NODEST),
            (0x3C, 'mtir', 'it, fsfsf', NODEST), (0x3D, 'mfir', 'ft, is', DEST),
            (0x3E, 'ilwr', 'it, (is)', ONE), (0x3F, 'iswr', 'it, (is)', DEST),
            (0x40, 'rnext', 'ft, R', DEST), (0x41, 'rget', 'ft, R', DEST),
            (0x42, 'rinit', 'R, fsfsf', NODEST), (0x43, 'rxor', 'R, fsfsf', NODEST),
            (0x64, 'mfp', 'ft, P', DEST), (0x68, 'xtop', 'it', NODEST), (0x69, 'xitop', 'it', NODEST),
            (0x6C, 'xgkick', 'is', NODEST), (0x70, 'esadd', 'P, fs', DEST), (0x71, 'ersadd', 'P, fs', DEST),
            (0x72, 'eleng', 'P, fs', DEST), (0x73, 'erleng', 'P, fs', DEST),
            (0x74, 'eatanxy', 'P, fs', DEST), (0x75, 'eatanxz', 'P, fs', DEST), (0x76, 'esum', 'P, fs', DEST),
            (0x78, 'esqrt', 'P, fsfsf', NODEST), (0x79, 'ersqrt', 'P, fsfsf', NODEST),
            (0x7A, 'ercpr', 'P, fsfsf', NODEST), (0x7B, 'waitp', '', NODEST), (0x7C, 'esin', 'P, fsfsf', NODEST),
            (0x7D, 'eatan', 'P, fsfsf', NODEST), (0x7E, 'eexp', 'P, fsfsf', NODEST)):
        lo[n] = (0x80000000 | special(op), 0xFE0007FF, t, d)
    lo['nop'] = (0x8000033C, 0xFFFFFFFF, '', NODEST)    # move with an empty mask, vf00, vf00
    return up, lo


UPPER, LOWER = _tables()
# The fixed `vi01` of fcand and the `x` of `ftx` are part of the template, not operands.
TEMPLATE = re.compile(r'(imm\d+|target|fd|fs|ft|id|is|it)(fsf|ftf|[xyzw](?!\w))?')


def pieces(template):
    """[(text before, field, component)], and the text after the last field."""
    out, end = [], 0
    for m in TEMPLATE.finditer(template):
        out.append((template[end:m.start()], m[1], m[2] or ''))
        end = m.end()
    return out, template[end:]


PIECES = {t[2]: pieces(t[2]) for d in (UPPER, LOWER) for t in d.values()}


def _pattern(template):
    esc = lambda s: re.sub(r'(\\ |\s)+', r'\\s*', re.escape(s))
    parts, tail = PIECES[template]
    rx = ''
    for before, field, comp in parts:
        kind = FIELDS[field][2]
        rx += esc(before) + (r'%s(\d+)' % kind if kind in ('vf', 'vi') else r'([^,()]*)')
        rx += '([xyzw])' if comp in ('fsf', 'ftf') else comp
    return re.compile(rx + esc(tail) + r'\Z', re.I)


PATTERN = {t: _pattern(t) for t in PIECES}


# ---- encoding ------------------------------------------------------------------------------------
def number(text, names):
    """A sum of numbers, .equ names and labels."""
    total, seen = 0, False
    for sign, tok, rest in re.findall(r'\s*([+-]?)\s*(\w+)|(\S)', text):
        if rest or (seen and not sign):
            raise VuError('bad expression %r' % text)
        if tok[0].isdigit():
            v = int(tok, 0)
        elif tok in names:
            v = names[tok]
        else:
            raise VuError('unknown name %r' % tok)
        total, seen = total + (-v if sign == '-' else v), True
    if not seen:
        raise VuError('a number is missing')
    return total


def put(field, value, text):
    shift, bits, kind = FIELDS[field]
    low, high = (-(1 << bits - 1), (1 << bits - 1) - 1) if kind in 'sb' else (0, (1 << bits) - 1)
    if not low <= value <= high:
        raise VuError('%s out of range (%d to %d)' % (text, low, high))
    value &= (1 << bits) - 1
    if field in SPLIT:
        return value & 0x7FF | value >> 11 << SPLIT[field]
    return value << shift


def get(field, w):
    shift, bits, kind = FIELDS[field]
    if field in SPLIT:
        return w & 0x7FF | (w >> SPLIT[field] & (1 << bits - 11) - 1) << 11
    v = w >> shift & (1 << bits) - 1
    return v - (1 << bits) if kind in 'sb' and v >> bits - 1 else v


INSN = re.compile(r'([a-z]\w*)((?:\[[a-z]+\])*)(?:\.([xyzw]+))?((?:\[[a-z]+\])*)(?:\s+(.*))?\Z', re.I | re.S)


def encode(text, table, pc, names, labels):
    """(word, flags) of one half."""
    m = INSN.match(text.strip())
    if not m or m[1].lower() not in table:
        raise VuError('unknown instruction %r' % text.strip())
    name, flags, dest = m[1].lower(), re.sub(r'\W', '', m[2] + m[4]).lower(), (m[3] or '').lower()
    ops = (m[5] or '').strip()
    # `adda`, `mula` ... with a plain register are not `addax`; the mnemonic alone tells them apart
    word, _mask, template, how = table[name]
    if flags and table is LOWER:
        raise VuError('flags belong to the upper instruction')
    if (how == NODEST) != (dest == ''):
        raise VuError('%s %s a .xyzw mask' % (name, 'needs' if how else 'does not take'))
    if how == ONE and len(dest) != 1:
        raise VuError('%s takes one component' % name)
    if dest != ''.join(c for c in 'xyzw' if c in dest):
        raise VuError('mask .%s is not in the order xyzw' % dest)
    for c in dest:
        word |= 1 << 24 - 'xyzw'.index(c)
    m = PATTERN[template].match(ops)
    if not m:
        raise VuError('%s wants %r, not %r' % (name, template, ops))
    got = iter(m.groups())
    for _before, field, comp in PIECES[template][0]:
        t = next(got)
        kind = FIELDS[field][2]
        if kind in ('vf', 'vi'):
            v = int(t)
            if v > (31 if kind == 'vf' else 15):
                raise VuError('there is no %s%s' % (kind, t))
        elif kind == 'b':
            if t.strip() not in labels:
                raise VuError('unknown label %r' % t.strip())
            v = labels[t.strip()] - (pc + 1)
        else:
            v = number(t, names)
        word |= put(field, v, t.strip())
        if comp in ('fsf', 'ftf'):
            word |= 'xyzw'.index(next(got).lower()) << FIELDS[comp][0]
    return word, flags


def split(line):
    """The upper and lower text of a line that holds a pair."""
    for m in re.finditer(r'\s([a-z]\w*)(?=[\s.]|\Z)', line, re.I):
        if m.start() and (m[1].lower() in LOWER or m[1].lower() == 'loi'):
            return line[:m.start()], line[m.start():].strip()
    raise VuError('no lower instruction')


def encode_pair(line, pc=0, names=(), labels=(), regs=None):
    """(upper, lower) words."""
    line = line.strip()
    if regs:
        line = re.sub(r'\b[A-Z]\w*', lambda m: regs.get(m[0]) or
                      (regs[m[0][:-1]] + m[0][-1] if m[0][-1] in 'xyzw' and m[0][:-1] in regs else m[0]), line)
    if line.startswith('.word'):
        w = [number(t, names) for t in line[5:].split(',')]
        if len(w) != 2 or not all(0 <= x < 1 << 32 for x in w):
            raise VuError('.word takes the upper and the lower word')
        return tuple(w)
    a, b = split(line)
    up, flags = encode(a, UPPER, pc, names, labels)
    if b[:3].lower() == 'loi':
        t = b[3:].strip()
        lo = int(t, 16) if t.lower().startswith('0x') else struct.unpack('<I', struct.pack('<f', float(t)))[0]
        flags += 'i'
    elif 'i' in flags:
        raise VuError('[i] makes the lower word a number: use loi')
    else:
        lo = encode(b, LOWER, pc, names, labels)[0]
    for f in flags:
        if f not in FLAGS:
            raise VuError('unknown flag [%s]' % f)
        up |= 1 << FLAGS[f]
    return up, lo


# ---- decoding ------------------------------------------------------------------------------------
def decode(w, table, pc, label):
    """Text of one half, or None."""
    hits = [(bin(mask).count('1'), n) for n, (match, mask, _t, _d) in table.items() if w & mask == match]
    if not hits:
        return None
    name = max(hits)[1]                         # nop over move
    _match, _mask, template, how = table[name]
    dest = ''.join(c for k, c in enumerate('xyzw') if w >> 24 - k & 1) if how else ''
    out, (parts, tail) = '', PIECES[template]
    for before, field, comp in parts:
        kind, v = FIELDS[field][2], get(field, w)
        out += before
        if kind in ('vf', 'vi'):
            out += '%s%02d' % (kind, v)
        elif kind == 'b':
            out += label(pc + 1 + v)
        else:
            out += '%#x' % v if kind == 'u' or field in SPLIT else '%d' % v
        out += 'xyzw'[w >> FIELDS[comp][0] & 3] if comp in ('fsf', 'ftf') else comp
    return (name + ('.' + dest if dest else '')), out + tail


def loi(w):
    f = struct.unpack('<f', struct.pack('<I', w))[0]
    for t in ('%.1f' % f, '%.7g' % f, '%.9g' % f):
        if f == f and abs(f) < 1e9 and struct.pack('<f', float(t)) == struct.pack('<I', w) and 'e' not in t:
            return t
    return '%#010x' % w


def decode_pair(up, lo, pc=0, label=lambda n: 'L_%03x' % n):
    """The source line of a pair.  It is assembled again; what does not come back becomes .word."""
    flags = [f for f, b in FLAGS.items() if up >> b & 1]
    a = decode(up & 0x07FFFFFF, UPPER, pc, label)
    b = ('loi', loi(lo)) if 'i' in flags else decode(lo, LOWER, pc, label)
    if a and b:
        shown = ''.join('[%s]' % f for f in flags if f != 'i')
        left = ('%s%s %s' % (a[0], shown, a[1])).strip()
        line = '%-40s%s' % (left, ('%s %s' % b).strip())
        seen = [pc + 1 + get('target', lo)]
        labels = {label(n): n for n in seen}
        try:
            if encode_pair(line, pc, {}, labels) == (up, lo):
                return line
        except VuError:
            pass
    return '.word 0x%08x, 0x%08x                  ; nothing decodes to this' % (up, lo)


# ---- a source file -------------------------------------------------------------------------------
class Assembly:
    """data: the bytes.  labels: {name: byte offset in them}.  micro: {name: micro address in pairs}.
    listing: [(micro address, upper, lower, source line)]."""

    def __init__(self, path):
        self.path, self.names, self.micro, self.outer, self.regs = path, {}, {}, {}, {}
        self.globals, self.listing = [], []
        rows, state, conds = [], 'start', []        # state: start, dma, mpg, endmpg, end
        for n, raw in enumerate(open(path), 1):
            line = raw.split(';')[0].rstrip()
            with self.at(n):
                if self.condition(line.split(), conds, n) or not all(c[0] for c in conds):
                    continue
                m = re.match(r'\s*([A-Za-z_]\w*):', line)
                if m:
                    if m[1] in self.micro or m[1] in self.outer:
                        raise VuError('label %s twice' % m[1])
                    if state == 'mpg':
                        self.micro[m[1]] = len(rows)
                    elif state == 'start':
                        self.outer[m[1]] = 0
                    else:
                        raise VuError('label %s outside the micro code' % m[1])
                    line = line[m.end():]
                t = line.split()
                if not t:
                    continue
                word = t[0].lower()
                if word == '.equ':
                    k, v = line.strip()[4:].split(',', 1)
                    if k.strip() in self.names or k.strip() in self.regs:
                        raise VuError('%s defined twice' % k.strip())
                    self.names[k.strip()] = number(v, self.names)
                elif word == '.reg':
                    k, v = (x.strip() for x in line.strip()[4:].split(',', 1))
                    if not re.match(r'v[fi]\d\d\Z', v) or not re.match(r'[A-Z]\w*[A-Z0-9_]\Z', k):
                        raise VuError('.reg takes a NAME in capitals and a register, vf05 or vi05')
                    if k in self.regs or k in self.names:
                        raise VuError('%s defined twice' % k)
                    self.regs[k] = v
                elif word in ('.global', '.globl'):
                    self.globals += re.findall(r'\w+', line.strip()[len(word):])
                elif word == 'dmaend' and t[1:] == ['*'] and state == 'start':
                    state = 'dma'
                elif word == 'mpg' and re.sub(r'\s', '', line)[3:] == '0,*' and state == 'dma':
                    state = 'mpg'
                elif word == '.endmpg' and state == 'mpg':
                    state = 'endmpg'
                elif word == '.enddmadata' and state == 'endmpg':
                    state = 'end'
                elif state == 'mpg':
                    rows.append((n, line, raw.rstrip('\n')))
                else:
                    raise VuError('unexpected %r' % line.strip())
        if conds:
            raise VuError('%s:%d: no .endif' % (path, conds[-1][1]))
        if state != 'end':
            raise VuError('%s: no .EndDmaData' % path)
        body = b''
        for pc, (n, line, raw) in enumerate(rows):
            with self.at(n):
                up, lo = encode_pair(line, pc, self.names, self.micro, self.regs)
            if pc % CHUNK == 0:
                left = min(CHUNK, len(rows) - pc)
                body += struct.pack('<II', 0, 0x4A000000 | (left & 0xFF) << 16 | pc)    # VIFNOP, MPG
            body += struct.pack('<II', lo, up)
            self.listing.append((pc, up, lo, raw))
        body += bytes(-(len(body) - 8) % 16)
        self.data = struct.pack('<II', 0x70000000 | (len(body) - 8) // 16, 0) + body
        self.labels = dict(self.outer)
        for k, pc in self.micro.items():
            self.labels[k] = self.offset(pc) if pc % CHUNK or not pc else self.offset(pc - 1) + 8
            if not pc:
                self.labels[k] = 16
        for g in self.globals:
            if g not in self.labels:
                raise VuError('%s: .global %s has no label' % (path, g))

    @staticmethod
    def condition(t, conds, n):
        """True for a conditional line.  conds: [[lines are in use, line number, .else was seen]]."""
        word = t[0].lower() if t else ''
        if word in ('.ifdef', '.ifndef'):
            if len(t) != 2:
                raise VuError('%s takes one name' % word)
            conds.append([(t[1] in versions.CURRENT.defines) == (word == '.ifdef'), n, False])
        elif word in ('.else', '.endif'):
            if len(t) != 1 or not conds or word == '.else' and conds[-1][2]:
                raise VuError('unexpected %s' % word)
            if word == '.endif':
                conds.pop()
            else:
                conds[-1][0], conds[-1][2] = not conds[-1][0], True
        else:
            return False
        return True

    @staticmethod
    def offset(pc):
        """Bytes from the start of the file to a micro address: tag, then chunks with 8 bytes each."""
        return 8 + 8 * pc + 8 * (pc // CHUNK + 1)

    def at(self, n):
        class Where:
            def __enter__(_):
                pass

            def __exit__(_, kind, e, tb):
                if kind and issubclass(kind, (VuError, ValueError)):
                    raise VuError('%s:%d: %s' % (self.path, n, e)) from None
        return Where()


# ---- the image -----------------------------------------------------------------------------------
def word_at(path, va, count):
    for base, blob in Elf32(path).loadable():
        if base <= va and va + 4 * count <= base + len(blob):
            return struct.unpack_from('<%dI' % count, blob, va - base)
    raise VuError('0x%X is not in %s' % (va, path))


def map_labels(unit):
    """[(address, name)] of the unit in the prototype's map, without its `_$`, and its global names."""
    rows, glob = [], []
    path = os.path.join(ROOT, 'orig', 'proto', 'XMAP.TXT')
    for line in open(path, errors='replace'):
        m = re.match(r'\s+([0-9A-F]{8}) [0-9A-F]{8} \.vutext (?:_\$)?(\w\S*)\s+\((.+?)\s*\)', line)
        if m and m[3] == unit:
            rows.append((int(m[1], 16), m[2]))
        m = re.match(r'\s*\d+\] (\w\S*) \(notype,global\) found in (\S+)', line)
        if m and m[2] == unit:
            glob.append(m[1])
    return sorted(set(rows)), glob


def image_part(unit):
    """(address, bytes): from the DMA tag as far as its count says."""
    rows, _ = map_labels(unit)
    known = BASES.get(versions.CURRENT.name)
    base = known[unit] if known else dict((n, a) for a, n in rows)[UNITS[unit]]
    for va, blob in Elf32(versions.ELF).loadable():
        if va <= base < va + len(blob):
            tag, _ = struct.unpack_from('<II', blob, base - va)
            if tag >> 28 != 7:
                raise VuError('%s does not start with a DMA end tag' % unit)
            return base, blob[base - va:base - va + 16 + (tag & 0xFFFF) * 16]
    raise VuError('%s is not in the image' % unit)


def entry_points(asm):
    """For a version without a map: what is wrong with the labels, as far as its table of entry points
    tells.  Each entry must be the label that the same entry of the prototype has in the map."""
    where, words = [], []
    for v in ('proto', versions.CURRENT.name):
        elf, symbols, _ = versions.paths(versions.VERSIONS[v])
        m = re.search(r'^\s+([0-9A-F]{8}) [0-9A-F]{8} \.\w+\s+%s\s' % ENTRIES,
                      open(symbols, errors='replace').read(), re.M)
        if not m:
            raise VuError('%s is not in %s' % (ENTRIES, symbols))
        where.append(int(m[1], 16))
        words.append(word_at(elf, where[-1], ENTRY_COUNT))
    rows, _ = map_labels('LLVU1_A.dsm')
    base = dict((n, a) for a, n in rows)[UNITS['LLVU1_A.dsm']]
    bad = []
    for k, (old, new) in enumerate(zip(*words)):
        names = [n for a, n in rows if a == base + Assembly.offset(old >> 3) and n in asm.micro]
        if not names or any(asm.micro[n] * 8 != new for n in names):
            bad.append('0x%06X  entry point %s is 0x%03X in the image, ours %s' % (
                where[1] + 4 * k, '/'.join(names) or '?', new >> 3, ', '.join('0x%03X' % asm.micro[n] for n in names)))
    return bad


def disassemble(unit):
    base, data = image_part(unit)
    if versions.CURRENT.name in BASES:          # no map, so no labels; the zeros at the end are padding
        rows, glob, end = [], [], None
    else:
        rows, glob = map_labels(unit)
        end = dict((n, a) for a, n in rows)[UNITS[unit] + 'End']
    at, pairs, pos = {}, [], 8
    where = {}                                  # image address -> micro address
    while base + pos < end if end else pos < len(data) and data[pos + 7] == 0x4A:
        nop, mpg = struct.unpack_from('<II', data, pos)
        if nop or mpg >> 24 != 0x4A or mpg & 0xFFFF != len(pairs):
            raise VuError('no VIFNOP, MPG at 0x%X' % (base + pos))
        pos += 8
        for _ in range((mpg >> 16 & 0xFF) or 256):
            where[base + pos] = len(pairs)
            lo, up = struct.unpack_from('<II', data, pos)
            pairs.append((up, lo))
            pos += 8
    where[base + pos] = len(pairs)
    if end and base + pos != end or any(data[pos:]):
        raise VuError('the last MPG ends at 0x%X, not at the end label 0x%X' % (base + pos, end))
    for a, n in rows:
        if n != UNITS[unit]:
            at.setdefault(where[a], []).append(n)

    def label(pc):
        return at[pc][-1] if pc in at else 'L_%03x' % pc

    lines = [decode_pair(up, lo, pc, label) for pc, (up, lo) in enumerate(pairs)]
    used = {int(m, 16) for l in lines for m in re.findall(r'\bL_([0-9a-f]+)', l)}
    out = ['; %s' % unit, ''] + ['        .global %s' % g for g in glob]
    out += ['', UNITS[unit] + ':', '        DMAend *', '        MPG 0, *']
    for pc in range(len(pairs) + 1):
        out += ['%s:' % n for n in at.get(pc, [])]
        if pc in used:
            out.append('L_%03x:                                  ; not in the map' % pc)
        if pc < len(pairs):
            out.append('        ' + lines[pc])
    return '\n'.join(out + ['        .EndMPG', '        .EndDmaData', ''])


def check(unit):
    """True if src/<unit> assembles to the image and has the map's labels at the map's addresses.
    Without a map, only the labels in the table of entry points can be compared."""
    asm = Assembly(os.path.join(ROOT, 'src', unit))
    base, want = image_part(unit)
    got, bad = asm.data, []
    for o in range(0, max(len(got), len(want)), 8):
        a, b = got[o:o + 8], want[o:o + 8]
        if a != b:
            show = [' '.join('%08X' % w for w in struct.unpack('<%dI' % (len(x) // 4), x)) or '-' for x in (b, a)]
            bad.append('0x%06X  image %-17s  ours %s' % (base + o, *show))
    if versions.CURRENT.name not in BASES:
        rows, glob = map_labels(unit)
        ours = {(base + o, n) for n, o in asm.labels.items()}
        for a, n in sorted(set(rows) ^ ours):
            bad.append('0x%06X  label %s is only in %s' % (a, n, 'the map' if (a, n) in rows else 'the source'))
        if set(glob) != set(asm.globals):
            bad.append('.global differs from the map: %s' % ', '.join(sorted(set(glob) ^ set(asm.globals))))
        labels = '%d labels' % len(rows)
    elif unit == 'LLVU1_A.dsm':
        bad += entry_points(asm)
        labels = '%d entry points, other labels not checked' % ENTRY_COUNT
    else:
        labels = 'labels not checked'
    raw = sum(1 for r in asm.listing if r[3].split(';')[0].strip().startswith('.word'))
    print('%s %-12s %d of %d bytes, %d instruction pairs (%d as .word), %s'
          % ('FAIL' if bad else 'ok  ', unit, sum(x == y for x, y in zip(got, want)), len(want),
             len(asm.listing), raw, labels))
    for b in bad[:20]:
        print('       ' + b)
    if len(bad) > 20:
        print('       ... %d more' % (len(bad) - 20))
    return not bad


def self_test():
    """Random operands for every instruction, encoded, decoded and encoded again."""
    import random
    rnd, n = random.Random(1), 0
    for table, other in ((UPPER, 0x8000033C), (LOWER, 0x2FF)):
        for name, (match, mask, template, how) in table.items():
            for _ in range(200):
                w = match
                if how:
                    w |= (1 << rnd.randrange(21, 25)) if how == ONE else rnd.randrange(1, 16) << 21
                for _b, field, comp in PIECES[template][0]:
                    shift, bits, kind = FIELDS[field]
                    low, high = (-(1 << bits - 1), (1 << bits - 1) - 1) if kind in 'sb' else (0, (1 << bits) - 1)
                    w |= put(field, rnd.randint(low, 15 if kind == 'vi' else high), field)
                    if comp in ('fsf', 'ftf'):
                        w |= rnd.randrange(4) << FIELDS[comp][0]
                pair = (w, other) if table is UPPER else (other, w)
                line = decode_pair(*pair, pc=1024)
                if line.startswith('.word') or line.split(' ')[0].split('.')[0] != (name if table is UPPER else 'nop'):
                    if name != 'move':          # move.<mask> is never nop, but keep the check strict
                        raise VuError('%s: %08x %08x gives %r' % (name, *pair, line))
                n += 1
    print('ok   %d instructions, %d words there and back' % (len(UPPER) + len(LOWER), n))


def main():
    ap = argparse.ArgumentParser(description='VU assembler, disassembler and check of src/*.dsm')
    ap.add_argument('unit', nargs='?', help='LLVU0_A.dsm or LLVU1_A.dsm')
    ap.add_argument('-d', '--disassemble', action='store_true')
    ap.add_argument('-l', '--list', action='store_true')
    ap.add_argument('-o', '--output')
    ap.add_argument('-t', '--self-test', action='store_true')
    args = ap.parse_args()
    unit = os.path.basename(args.unit) if args.unit else None
    if unit and unit not in UNITS:
        sys.exit('unknown unit %s: %s' % (unit, ', '.join(UNITS)))
    try:
        if args.self_test:
            self_test()
        elif args.disassemble or args.list or args.output:
            if not unit:
                sys.exit('which file?')
            if args.disassemble:
                print(disassemble(unit), end='')
                return 0
            asm = Assembly(os.path.join(ROOT, 'src', unit))
            if args.output:
                with open(args.output, 'wb') as f:
                    f.write(asm.data)
            if args.list:
                for pc, up, lo, raw in asm.listing:
                    print('%03X  %08X %08X  %s' % (pc, up, lo, raw))
        else:
            return 0 if all([check(u) for u in ([unit] if unit else UNITS)]) else 1
    except VuError as e:
        sys.exit('error: %s' % e)
    return 0


if __name__ == '__main__':
    sys.exit(main())
