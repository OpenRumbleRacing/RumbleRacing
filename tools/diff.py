#!/usr/bin/env python3
"""Compile one src/*.c and diff it against the original function.

    tools/diff.py Input_GetPadType

Compiles src/<Name>.c with tools/mwcc.sh, disassembles the <Name> symbol out of
the resulting object, and lines it up against the same function in
orig/SLUS_201.74.

Both sides are symbolised before comparing, so an address that the target
reaches as `addiu $v0, $gp, -0x24d4` and the fresh object reaches as a
relocation against gExtCtrlInfo compare equal.  That matters because your
scratch object will never be assigned the same $gp displacement as the real
link -- it does not contain the rest of the translation unit's globals.
"""
import argparse
import difflib
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from elf32 import (Elf32, RELOC_NAMES, R_MIPS_26, R_MIPS_CALL16, R_MIPS_HI16,
                   R_MIPS_LO16)
from r5900 import BRANCHES, Program, decode
from xmap import Xmap

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GP_RE = re.compile(r'(-?0x[0-9a-fA-F]+)\(\$gp\)|\$gp, (-?0x[0-9a-fA-F]+)')
# The immediate, never the digit inside a register name ($v0, $f12).
IMM_RE = re.compile(r'(?<![\w$])-?(?:0x[0-9a-fA-F]+|\d+)(?=$|\()')


def with_imm(ops, text):
    """Replace the immediate; capstone prints a zero displacement as `($v1)`."""
    new, n = IMM_RE.subn(lambda _m: text, ops, count=1)
    return new if n else ops.replace('(', text + '(', 1)


def sym_plus(name, off):
    return name + ('+%#x' % off if off else '')


def simm(w):
    return ((w & 0xFFFF) ^ 0x8000) - 0x8000


GREEN, RED, YELLOW, DIM, RESET = '\033[32m', '\033[31m', '\033[33m', '\033[2m', '\033[0m'


def target_side(prog, start, names, xmap):
    """[(mnemonic, symbolised operands)] for the original function."""
    st = prog.funcs[start]
    rows = []

    # Pair each lui with the instructions that complete its address.
    absolute, lui = {}, {}
    for a in range(start, st['end'], 4):
        w = prog.word(a)
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        if op == 0x0F:
            lui[rt] = (a, (w & 0xFFFF) << 16)
        elif rs in lui and (op == 0x09 or op >= 0x20):
            sym = xmap.label(lui[rs][1] + simm(w))
            if sym:
                absolute[lui[rs][0]] = '%%hi(%s)' % sym
                absolute[a] = '%%lo(%s)' % sym

    for a in range(start, st['end'], 4):
        i = prog.ins.get(a)
        if i is None:
            rows.append(('.word', '0x%08X' % prog.word(a)))
            continue
        ops = i.ops
        if a in absolute:
            ops = with_imm(ops, absolute[a])
        elif GP_RE.search(ops):
            sym = xmap.label(prog.gp + simm(i.word))
            if sym:
                ops = with_imm(ops, '%%gp_rel(%s)' % sym)
        if i.mnemonic in ('jal', 'j') and i.target in names:
            ops = names[i.target][0]
        elif i.mnemonic in ('jal', 'j') and i.target is not None:
            ops = 'func_%08X' % i.target
        elif i.target is not None and start <= i.target < st['end']:
            ops = re.sub(r'0x[0-9a-fA-F]+$', '.L%+d' % (i.target - a), ops)
        rows.append((i.mnemonic, ops))
    return rows


def current_side(objpath, func):
    """[(mnemonic, symbolised operands)] for the freshly compiled function."""
    obj = Elf32(objpath)
    syms = obj.symbols()
    hit = [s for s in syms if s.name == func and s.size]
    if not hit:
        hit = [s for s in syms if s.name == func]
    if not hit:
        sys.exit('%s: symbol %s not found (compile failed?)' % (objpath, func))
    sym = hit[0]
    if not 0 < sym.shndx < len(obj.sections):
        sys.exit('%s: %s is not defined in this unit' % (objpath, func))
    blob = obj.section_data(obj.sections[sym.shndx])   # one .text per function
    size = sym.size or (len(blob) - sym.value)
    ins = decode(blob[sym.value:sym.value + size], 0)
    relocs = obj.relocs_for(sym.shndx)

    def resolve(r, addend):
        s = syms[r.sym]
        if s.info & 15 == 3:        # section symbol: name the object inside it
            for o in syms:
                if o.shndx == s.shndx and o.info & 15 != 3 and \
                        o.value <= addend < o.value + max(o.size, 1):
                    return sym_plus(o.name, addend - o.value)
            return sym_plus(obj.sections[s.shndx].name, addend)
        return sym_plus(s.name, addend)

    # REL objects split an address addend across the HI16/LO16 pair.
    hi_addend, pending = {}, []
    for off, r in sorted(relocs.items()):
        w = int.from_bytes(blob[off:off + 4], 'little')
        if r.type == R_MIPS_HI16:
            pending.append((off, r.sym, (w & 0xFFFF) << 16))
        elif r.type == R_MIPS_LO16:
            for o, sy, hv in pending:
                if sy == r.sym:
                    hi_addend[o] = hi_addend[off] = hv + simm(w)

    rows = []
    for off in range(0, size, 4):
        i = ins.get(off)
        if i is None:
            rows.append(('.word', '?'))
            continue
        ops = i.ops
        r = relocs.get(sym.value + off)
        if r is not None:
            kind = RELOC_NAMES.get(r.type, str(r.type))
            if r.type in (R_MIPS_26, R_MIPS_CALL16):
                ops = syms[r.sym].name
            else:
                add = hi_addend.get(sym.value + off, simm(i.word))
                ops = with_imm(ops, '%%%s(%s)' % (kind, resolve(r, add)))
        elif i.target is not None and (i.mnemonic in BRANCHES or i.mnemonic == 'j'):
            ops = re.sub(r'(0x[0-9a-fA-F]+|\d+)$', '.L%+d' % (i.target - off), ops)
        rows.append((i.mnemonic, ops))
    return rows


def render(rows):
    return ['%-8s %s' % r for r in rows]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('func')
    ap.add_argument('--no-compile', action='store_true')
    ap.add_argument('--flags', default='-O4,p -sdatathreshold 2048 -str readonly')
    args = ap.parse_args()

    prog = Program(Elf32(os.path.join(ROOT, 'orig', 'SLUS_201.74')))
    xmap = Xmap(os.path.join(ROOT, 'orig', 'XMAP.TXT'))
    names = xmap.names(prog)
    addr = next((a for a, (n, _f) in names.items() if n == args.func), None)
    if addr is None:
        sys.exit('%s is not in the link map' % args.func)
    unit = names[addr][1]

    src = os.path.join(ROOT, 'src', unit)
    obj = os.path.join(ROOT, 'build', unit[:-2] + '.o')
    if not os.path.exists(src):
        sys.exit('%s does not exist yet -- %s lives in %s'
                 % (os.path.relpath(src, ROOT), args.func, unit))

    if not args.no_compile:
        os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
        cmd = [os.path.join(ROOT, 'tools', 'mwcc.sh'), '-c',
               *args.flags.split(), '-i', os.path.join(ROOT, 'include'),
               '-o', obj, src]
        print(DIM + '$ ' + ' '.join(cmd) + RESET)
        r = subprocess.run(cmd, capture_output=True, text=True)
        noise = re.compile(r'mvk-info|^\s+VK_|MoltenVK|Vulkan')
        for line in (r.stdout + r.stderr).splitlines():
            if line.strip() and not noise.search(line):
                print(DIM + '  ' + line + RESET)
        if r.returncode != 0 or not os.path.exists(obj):
            sys.exit('compile failed')

    tgt = render(target_side(prog, addr, names, xmap))
    cur = render(current_side(obj, args.func))

    sm = difflib.SequenceMatcher(a=tgt, b=cur, autojunk=False)
    print('\n%-46s | %s' % ('TARGET  0x%08X' % addr, 'CURRENT  ' + os.path.relpath(obj, ROOT)))
    print('-' * 46 + '-+-' + '-' * 46)
    same = 0
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == 'equal':
            for k in range(i2 - i1):
                print('%s%-46s | %-46s%s' % (GREEN, tgt[i1 + k], cur[j1 + k], RESET))
            same += i2 - i1
        else:
            n = max(i2 - i1, j2 - j1)
            for k in range(n):
                l = tgt[i1 + k] if i1 + k < i2 else ''
                r = cur[j1 + k] if j1 + k < j2 else ''
                col = YELLOW if (l and r) else RED
                print('%s%-46s | %-46s%s' % (col, l, r, RESET))
    total = max(len(tgt), len(cur))
    pct = 100.0 * same / total if total else 0.0
    print('-' * 46 + '-+-' + '-' * 46)
    print('%d/%d instructions match  (%.1f%%)   target %d insns, current %d insns'
          % (same, total, pct, len(tgt), len(cur)))
    return 0 if same == total == len(tgt) else 1


if __name__ == '__main__':
    sys.exit(main())
