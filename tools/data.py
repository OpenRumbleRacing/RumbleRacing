#!/usr/bin/env python3
"""Compare the initialised data that src/ defines with the image.

    [VERSION=release] tools/data.py [-v] [Unit.c ...]

`tools/match.py` compares functions, and the contents of a constant only when the
constant has no name in the symbol list.  This checks the named objects: tables,
strings, initial values.  A pointer is right if it holds the address of the symbol
it names, or, for an object with no known address, if what it points to is the same.
"""
import argparse
import os
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from match import BUILD, CURRENT, ELF, ROOT, SYMBOLS, Elf32, Program, Unit, Xmap, compile_unit

NOBITS = 8
R_MIPS_32 = 2


class Data:
    def __init__(self, unit, prog):
        self.u, self.prog = unit, prog
        self.done = {}

    def read(self, a, n):
        return bytes(self.prog.word(x & ~3) >> 8 * (x & 3) & 0xFF for x in range(a, a + n))

    def compare(self, s, base):
        """-> None if object `s` of our unit equals the image at `base`, else what differs"""
        if (s.name, base) in self.done:
            return self.done[s.name, base]
        self.done[s.name, base] = None          # a table can point back to itself
        self.done[s.name, base] = r = self._compare(s, base)
        return r

    def _compare(self, s, base):
        obj = self.u.obj
        sec = obj.sections[s.shndx]
        n = s.size
        try:
            got = self.read(base, n)
        except Exception:
            return 'address %08X is not in the file' % base
        if sec.type == NOBITS:
            return None if not any(got) else 'zero here, not zero in the image'
        ours = bytearray(obj.section_data(sec)[s.value:s.value + n])
        for off, r in obj.relocs_for(s.shndx).items():
            o = off - s.value
            if not 0 <= o < n:
                continue
            if r.type != R_MIPS_32:
                return '+%#x: relocation type %d' % (o, r.type)
            key, known, add = self.u.target(r, int.from_bytes(ours[o:o + 4], 'little'))
            want = int.from_bytes(got[o:o + 4], 'little')
            if known is not None:
                if known + add != want:
                    return '+%#x: points to %s (%08X), the image has %08X' % (o, key, known + add, want)
            else:
                t = next((x for x in self.u.syms if x.name == key and x.size
                          and 0 < x.shndx < len(obj.sections)), None)
                if t is None:
                    return '+%#x: %s has no known address, the image has %08X' % (o, key, want)
                bad = self.compare(t, want - add)
                if bad:
                    text = obj.section_data(obj.sections[t.shndx])[t.value:t.value + t.size] \
                        if obj.sections[t.shndx].type != NOBITS else b''
                    return '+%#x -> %r: %s' % (o, bytes(text[:40]), bad)
            ours[o:o + 4] = got[o:o + 4]
        bad = [i for i in range(n) if ours[i] != got[i]]
        if not bad:
            return None
        i = bad[0] & ~3
        return '+%#x: %s, the image has %s (%d bytes differ)' % (
            i, bytes(ours[i:i + 24]), got[i:i + 24], len(bad))


def place(u, prog, unit, where):
    """Give the objects that are not in the symbol list the address the matching functions use"""
    for n in u.in_order(prog, lambda n: where.get((n, unit))):
        a = where.get((n, unit))
        size = a and (prog.funcs.get(a) or prog.analyze(a) or {}).get('size')
        if size == u.funcs[n].size:
            before = dict(u.inferred)
            bad, _, _ = u.compare(n, a, size)
            if bad:
                u.inferred = before


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('units', nargs='*')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--out', default=BUILD)
    ap.add_argument('-v', '--verbose', action='store_true', help='also list objects with no known address')
    args = ap.parse_args()
    prog, xmap = Program(Elf32(ELF)), Xmap(SYMBOLS)
    where = {(n, f): a for a, (n, f) in xmap.names(prog).items()}
    units = args.units or sorted(f for f in os.listdir(os.path.join(ROOT, 'src')) if f.endswith('.c'))
    os.makedirs(os.path.join(ROOT, args.out), exist_ok=True)
    with ThreadPoolExecutor(args.jobs) as ex:
        built = list(ex.map(lambda x: compile_unit(x, out=args.out), units))
    ok = bad = unknown = size = 0
    seen, done = {}, []             # seen: global name -> {address: units that use it there}
    for unit, path, log in built:
        if path is None:
            print('FAIL %s does not compile\n%s' % (unit, log))
            bad += 1
            continue
        u = Unit(path, prog, xmap.addresses(unit))
        place(u, prog, unit, where)
        done.append((unit, u))
        for s in u.syms:
            if s.info >> 4 == 1 and s.name in u.inferred:
                seen.setdefault(s.name, {}).setdefault(u.inferred[s.name], []).append(unit)
    for name, at in sorted(seen.items()):
        if len(at) > 1:
            bad += 1
            print('FAIL %-32s is at more than one address: %s' % (
                name, ', '.join('%08X (%s)' % (a, ' '.join(us)) for a, us in sorted(at.items()))))
    for unit, u in done:
        d = Data(u, prog)
        for s in u.syms:
            if s.info & 15 != 1 or not s.size or not 0 < s.shndx < len(u.obj.sections):
                continue
            if u.obj.sections[s.shndx].type == NOBITS or s.name.startswith('@'):
                continue
            a = u.addrs.get(s.name, u.inferred.get(s.name))
            if a is None and s.info >> 4 == 1 and s.name in seen:
                a = min(seen[s.name])
            if a is None:
                unknown += 1
                if args.verbose:
                    print('--   %-32s %-12s no known address' % (s.name, unit))
                continue
            why = d.compare(s, a)
            if why:
                bad += 1
                print('FAIL %-32s %-12s %s' % (s.name, unit, why))
            else:
                ok += 1
                size += s.size
    print('\n%d of %d data objects match (%d bytes); %d have no known address in the %s'
          % (ok, ok + bad, size, unknown, CURRENT.title))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
