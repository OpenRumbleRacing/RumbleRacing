#!/usr/bin/env python3
"""Check every asm/*.s line against orig/SLUS_201.74.

Each generated line carries /* ADDR WORD */.  This re-reads those words out of
the image and confirms they match and that addresses run consecutively, so a
hand edit or a decoder regression cannot slip through unnoticed.
"""
import glob
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from elf32 import Elf32

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LINE = re.compile(r'/\* ([0-9A-F]{6}) ([0-9A-F]{8}) \*/')


def main():
    elf = Elf32(os.path.join(ROOT, 'orig', 'SLUS_201.74'))
    files = sorted(glob.glob(os.path.join(ROOT, 'asm', '*.s')))
    if not files:
        sys.exit('no asm/*.s yet -- run `make asm`')
    bad = 0
    for path in files:
        n, problems, prev = 0, [], None
        for m in LINE.finditer(open(path).read()):
            a, w = int(m.group(1), 16), int(m.group(2), 16)
            real = elf.word(a)
            if real != w:
                problems.append('0x%06X: file %08X, image %08X' % (a, w, real))
            if prev is not None and a != prev + 4:
                problems.append('0x%06X: gap after 0x%06X' % (a, prev))
            prev, n = a, n + 1
        name = os.path.basename(path)
        if problems:
            bad += 1
            print('FAIL %-34s %2d insns' % (name, n))
            for p in problems[:5]:
                print('       %s' % p)
        else:
            print('ok   %-34s %2d insns' % (name, n))
    print('\n%d file(s), %d bad' % (len(files), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
