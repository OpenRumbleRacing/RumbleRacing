#!/usr/bin/env python3
"""Summary of the image, its link map and its build configuration.

    tools/names.py              totals, and the largest source files
    tools/names.py --threshold  re-derive the -sdatathreshold bracket
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from elf32 import Elf32
from r5900 import Program
from xmap import Xmap

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--threshold', action='store_true')
    ap.add_argument('--files', type=int, default=20)
    args = ap.parse_args()

    elf = Elf32(os.path.join(ROOT, 'orig', 'SLUS_201.74'))
    xmap = Xmap(os.path.join(ROOT, 'orig', 'XMAP.TXT'))

    if args.threshold:
        small, large = xmap.sdata_threshold_bracket()
        print('largest object in small data : %#7x  %-24s (%s)' % (small.size, small.name, small.file))
        print('smallest object in large data: %#7x  %-24s (%s)' % (large.size, large.name, large.file))
        print()
        print('=> -sdatathreshold N satisfies %d <= N < %d' % (small.size, large.size))
        rounds = [n for n in (8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096)
                  if small.size <= n < large.size]
        if len(rounds) == 1:
            print('=> the only round value in that window is %d' % rounds[0])
        return

    prog = Program(Elf32(os.path.join(ROOT, 'orig', 'SLUS_201.74')))
    names = xmap.names(prog)
    files = {}
    for a, (n, f) in names.items():
        files.setdefault(f, []).append(prog.funcs[a]['size'])
    print('image      : %s' % os.path.relpath(elf.path, ROOT))
    print('compiler   : %s' % elf.comment().replace(b'\0', b' ').decode().strip())
    print('$gp        : 0x%08X' % prog.gp)
    print('decoded    : %d of %d words (%.1f%%)'
          % (len(prog.ins), prog.size // 4, 100.0 * len(prog.ins) / (prog.size // 4)))
    print('call graph : %d call targets, %d clean bodies' % (len(prog.callers), len(prog.funcs)))
    print('named      : %d functions across %d source files' % (len(names), len(files)))
    print()
    print('%-28s %-10s %s' % ('source file', 'functions', 'bytes'))
    for f, sizes in sorted(files.items(), key=lambda kv: -sum(kv[1]))[:args.files]:
        print('%-28s %-10d %d' % (f, len(sizes), sum(sizes)))


if __name__ == '__main__':
    main()
