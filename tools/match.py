#!/usr/bin/env python3
"""Byte-match every function in src/ against orig/<version>/SLUS_201.74.

    [VERSION=release] tools/match.py [Function ...]

Compiles each needed translation unit with tools/mwcc.sh, applies the object's
relocations using the prototype's real addresses, and compares the resulting
words with the image.  All addresses come from the link map, or from the name for
`func_XXXXXXXX` / `D_XXXXXXXX`.

A symbol the map does not have (a literal, an invented name) is placed at
whatever address the image uses, and every use in the unit must then agree.
Functions that rely on one are listed as `ok*` with the inferred address, and
any initialised data behind it (string literals) must equal the image's bytes.
"""
import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from elf32 import (Elf32, R_MIPS_26, R_MIPS_CALL16, R_MIPS_GPREL16,
                   R_MIPS_HI16, R_MIPS_LO16)
from r5900 import Program
from xmap import Xmap

from versions import BUILD, CURRENT, DEFINES, ELF, ROOT, SYMBOLS

FLAGS = ['-O4,p', '-sdatathreshold', '2048', '-str', 'readonly']
STT_FUNC = 2


def simm(w):
    return ((w & 0xFFFF) ^ 0x8000) - 0x8000


def dropped_by_linker(path):
    """-> {(function, unit)} that the link map lists as left out of the executable"""
    return set(re.findall(r'^\t([A-Za-z_]\w*)\t\((\w+\.c) \)$', open(path, errors='replace').read(), re.M))


def compile_unit(unit, flags=FLAGS, out=BUILD):
    """-> (unit, object path or None, compiler output)"""
    obj = os.path.join(ROOT, out, unit[:-2] + '.o')
    if os.path.exists(obj):
        os.remove(obj)          # never compare against a stale object
    # Relative paths: the length of a full path can change the order in which mwcc loads constants.
    r = subprocess.run([os.path.join('tools', 'mwcc.sh'), '-c', *flags, *DEFINES, '-i', 'include',
                        '-o', os.path.relpath(obj, ROOT), 'src/' + unit],
                       capture_output=True, text=True, cwd=ROOT)
    good = r.returncode == 0 and os.path.exists(obj)
    return unit, obj if good else None, r.stdout + r.stderr


class Unit:
    def __init__(self, path, prog, addrs):
        self.obj, self.prog, self.addrs = Elf32(path), prog, addrs
        self.syms = self.obj.symbols()
        self.inferred = {}      # symbol key -> address read from the image
        self.funcs = {s.name: s for s in self.syms if s.info & 15 == STT_FUNC
                      and 0 < s.shndx < len(self.obj.sections)}

    def word(self, off):
        return int.from_bytes(self.blob[off:off + 4], 'little')

    def target(self, r, addend):
        """-> (key, known address or None, offset from that symbol)"""
        s = self.syms[r.sym]
        if s.info & 15 == 3:    # section symbol: name the object inside it
            for o in self.syms:
                if o.shndx == s.shndx and o.info & 15 != 3 and \
                        o.value <= addend < o.value + max(o.size, 1):
                    return o.name, self.addrs.get(o.name), addend - o.value
            return 'section %d' % s.shndx, None, addend
        return s.name, self.addrs.get(s.name), addend

    def place(self, key, known, off, seen, used):
        if known is not None:
            return known + off
        used.add(key)
        return self.inferred.setdefault(key, seen - off) + off

    def bad_contents(self, key):
        """True if the object holds bytes for `key` that the image does not have
        at the inferred address.  Data containing relocations is not checked."""
        base = self.inferred[key]
        if key.startswith('section '):
            return True         # could not be named, so nothing was verified
        s = next(x for x in self.syms if x.name == key)
        if not 0 < s.shndx < len(self.obj.sections) or not s.size:
            return False        # external: only the address is inferred
        sec = self.obj.sections[s.shndx]
        if sec.type == 8 or self.obj.relocs_for(s.shndx):
            return False
        want = self.obj.section_data(sec)[s.value:s.value + s.size]
        got = bytes(self.prog.word(a & ~3) >> 8 * (a & 3) & 0xFF
                    for a in range(base, base + s.size))
        return want != got

    def in_order(self, prog, addr):
        """The functions by address, those of the wrong size last: their words do not line up
        with the image, so an address inferred from one could be wrong for all the others."""
        size = lambda n: prog.funcs.get(addr(n), {}).get('size')
        return sorted(self.funcs, key=lambda n: (self.funcs[n].size != size(n), self.funcs[n].value))

    def compare(self, name, start, size):
        """-> (bad [(offset, want, got)], inferred symbols used, our size)"""
        s = self.funcs[name]
        self.blob = self.obj.section_data(self.obj.sections[s.shndx])
        self.relocs = self.obj.relocs_for(s.shndx)
        img = [self.prog.word(start + o) for o in range(0, size, 4)]
        got = [self.word(s.value + o) for o in range(0, s.size, 4)]
        used, his, paired = set(), [], set()
        for o in range(0, min(size, s.size), 4):
            r = self.relocs.get(s.value + o)
            if r is None:
                continue
            w, t = got[o // 4], img[o // 4]
            if r.type in (R_MIPS_26, R_MIPS_CALL16):
                key, known, off = self.target(r, (w & 0x3FFFFFF) << 2)
                a = self.place(key, known, off, (t & 0x3FFFFFF) << 2, used)
                got[o // 4] = w & 0xFC000000 | a >> 2 & 0x3FFFFFF
            elif r.type == R_MIPS_GPREL16:
                key, known, off = self.target(r, simm(w))
                a = self.place(key, known, off, self.prog.gp + simm(t), used)
                got[o // 4] = w & 0xFFFF0000 | (a - self.prog.gp) & 0xFFFF
            elif r.type == R_MIPS_HI16:
                his.append((o, r.sym))
            elif r.type == R_MIPS_LO16:
                pair = [h for h in his if h[1] == r.sym]
                hi = pair[-1][0] if pair else None
                hv = (self.word(s.value + hi) & 0xFFFF) << 16 if pair else 0
                seen = ((img[hi // 4] & 0xFFFF) << 16 if pair else 0) + simm(t)
                key, known, off = self.target(r, hv + simm(w))
                a = self.place(key, known, off, seen, used)
                got[o // 4] = w & 0xFFFF0000 | a & 0xFFFF
                # A `lui` belongs to the first %lo after it; later ones may only reuse the last.
                for h in {h for h, _ in pair if h not in paired} | ({hi} if pair else set()):
                    paired.add(h)
                    got[h // 4] = got[h // 4] & 0xFFFF0000 | (a + 0x8000) >> 16 & 0xFFFF
            else:
                raise ValueError('%s: relocation type %d' % (name, r.type))
        n = max(len(img), len(got))
        img += [None] * (n - len(img))
        got += [None] * (n - len(got))
        return ([(4 * i, a, b) for i, (a, b) in enumerate(zip(img, got)) if a != b],
                used, s.size)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='*')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--flags', default=' '.join(FLAGS))
    ap.add_argument('--out', default=BUILD, help='object directory, relative to the root')
    ap.add_argument('-q', '--quiet', action='store_true', help='only print failures')
    args = ap.parse_args()

    prog = Program(Elf32(ELF))
    xmap = Xmap(SYMBOLS)
    where = {(n, f): a for a, (n, f) in xmap.names(prog).items()}

    units = sorted(f for f in os.listdir(os.path.join(ROOT, 'src')) if f.endswith('.c'))
    if args.names:          # only build the units that mention what was asked for
        rx = re.compile(r'\b(?:%s)\(' % '|'.join(map(re.escape, args.names)))
        units = [u for u in units if rx.search(open(os.path.join(ROOT, 'src', u)).read())]
    os.makedirs(os.path.join(ROOT, args.out), exist_ok=True)
    with ThreadPoolExecutor(args.jobs) as ex:
        built = list(ex.map(lambda u: compile_unit(u, args.flags.split(), args.out), units))

    dropped = dropped_by_linker(SYMBOLS)
    ok = total = absent = 0
    failed = False
    found = set()
    for unit, path, log in built:
        if path is None:
            failed = True
            print('FAIL %s does not compile\n%s' % (unit, log))
            continue
        u = Unit(path, prog, xmap.addresses(unit))
        for n in list(u.funcs):
            m = re.fullmatch(r'(?:func|D)_([0-9A-F]{8})', n)
            if m:
                where[n, unit] = int(m.group(1), 16)
        for s in u.syms:
            m = re.fullmatch(r'(?:func|D)_([0-9A-F]{8})', s.name)
            if m:
                u.addrs[s.name] = int(m.group(1), 16)
        for n in u.in_order(prog, lambda n: where.get((n, unit))):
            if args.names and n not in args.names:
                continue
            found.add(n)
            if (n, unit) in dropped and not where.get((n, unit)):
                print('--   %-36s %s: dropped by the linker, not in the image, not counted' % (n, unit))
                continue
            a = where.get((n, unit))
            if a is None and CURRENT.name != 'proto':
                absent += 1
                if args.names:
                    print('--   %-36s %s: no address known in this version' % (n, unit))
                continue
            total += 1
            size = a and (prog.funcs.get(a) or prog.analyze(a) or {}).get('size')
            if not size:
                print('FAIL %-36s %s: no such function in the image' % (n, unit))
                continue
            bad, used, mine = u.compare(n, a, size)
            if bad:
                print('FAIL %-36s %-12s %3d of %3d words differ, size %#x (image %#x)'
                      % (n, unit, len(bad), size // 4, mine, size))
                continue
            wrong = [k for k in sorted(used) if u.bad_contents(k)]
            if wrong:
                print('FAIL %-36s %-12s contents differ: %s' % (n, unit, ', '.join(wrong)))
                continue
            ok += 1
            if not args.quiet:
                note = ', '.join('%s=%08X' % (k, u.inferred[k]) for k in sorted(used))
                print('ok%s  %-36s %-12s %#x %s' % ('*' if used else ' ', n, unit, size, note))
    for n in args.names:
        if n not in found:
            failed = True
            print('FAIL %s is not defined in src/' % n)
    print('\n%d of %d functions byte-match%s' % (
        ok, total, '; %d have no known address in the %s' % (absent, CURRENT.title) if absent else ''))
    return 1 if failed or ok != total else 0


if __name__ == '__main__':
    sys.exit(main())
