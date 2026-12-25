#!/usr/bin/env python3
"""Tally how offsets and constants differ between the prototype and the release.

    tools/moves.py REGEX [LO HI]        offsets of loads, stores and addiu in paired functions
    tools/moves.py -w REGEX [LO HI]     values built with lui: globals and offsets above 0x7FFF

REGEX matches `File.c:Function`.  Each row is an offset of the prototype and what stands in its place in the
release, with counts and examples; most rows of one structure move together, which shows where a member was added.
"""
import argparse
import collections
import difflib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import versions
from elf32 import Elf32
from findsyms import Program, references, simm
from xmap import Xmap

MEMORY = set(range(32, 47)) | {26, 27, 30, 31, 49, 54, 55, 57, 62, 63}
IMMEDIATE = MEMORY | {8, 9, 10, 11, 12, 13, 14, 15, 24, 25}


def load(name):
    elf, symbols, _ = versions.paths(versions.VERSIONS[name])
    return Program(Elf32(elf)), {(n, f): (a, z) for a, (z, n, f) in Xmap(symbols).functions().items()}


def shape(w):
    op = w >> 26
    return w & 0xFFFF0000 if op in IMMEDIATE else op << 26 if op in (2, 3) else w


def values(prog, start, words):
    base, prog.base = prog.base, 0
    try:
        out = {i: a for i, (a, j) in references(prog, start, words).items()}
    finally:
        prog.base = base
    for i, w in enumerate(words):
        if w >> 26 == 13:
            for u in reversed(words[max(0, i - 8):i]):
                if u >> 26 == 15 and u >> 16 & 31 == w >> 21 & 31:
                    out[i] = (u & 0xFFFF) << 16 | w & 0xFFFF
                    break
    return out


def offsets(words):
    out = {}
    for i, w in enumerate(words):
        rs = w >> 21 & 31
        if (w >> 26 in MEMORY or w >> 26 in (9, 25)) and rs not in (0, 28, 29) and not any(
                u >> 26 == 15 and u >> 16 & 31 == rs for u in words[max(0, i - 5):i]):
            out[i] = simm(w)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-w', '--wide', action='store_true')
    ap.add_argument('regex')
    ap.add_argument('range', nargs='*', type=lambda x: int(x, 0))
    args = ap.parse_args()
    lo, hi = args.range or ((0x10000, 1 << 32) if args.wide else (0, 0x8000))
    (P, old), (Q, new) = load('proto'), load('release')
    count, names = collections.defaultdict(collections.Counter), collections.defaultdict(set)
    for k, (a, z) in old.items():
        if k not in new or not re.search(args.regex, '%s:%s' % (k[1], k[0])):
            continue
        b, y = new[k]
        u, v = [P.word(a + i) for i in range(0, z, 4)], [Q.word(b + i) for i in range(0, y, 4)]
        ou, ov = (values(P, a, u), values(Q, b, v)) if args.wide else (offsets(u), offsets(v))
        for i, j, n in difflib.SequenceMatcher(None, list(map(shape, u)), list(map(shape, v)),
                                               autojunk=False).get_matching_blocks():
            for d in range(n if n > 2 else 0):
                x = ou.get(i + d)
                if x is not None and lo <= x < hi and j + d in ov:
                    count[x][ov[j + d]] += 1
                    names[x, ov[j + d]].add(k[0])
    for x in sorted(count):
        print('%6X: %s' % (x, '  '.join('%X x%d%s' % (
            y & 0xFFFFFFFF, n, ' (%s)' % ', '.join(sorted(names[x, y])[:2]) if y != x else '')
            for y, n in count[x].most_common(5))))


if __name__ == '__main__':
    main()
