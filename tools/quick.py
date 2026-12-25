#!/usr/bin/env python3
"""The fast edit loop: recompile only what changed, compare, show compact diffs.

    tools/quick.py                  every unit; what changed since the last run, and the total
    tools/quick.py Name File.c ...  those functions; a diff for each that differs
    tools/quick.py -n Name          the whole function side by side, not just the differences

The comparison is match.py's; `make match` rebuilds everything and stays the check that counts.
"""
import argparse
import difflib
import json
import os
import pickle
import re
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diff
from match import ROOT, FLAGS, Elf32, Program, Unit, Xmap, compile_unit

SRC, INC, OUT = (os.path.join(ROOT, d) for d in ('src', 'include', 'build'))


def image():
    """The decoded image, kept in build/ because decoding takes seconds."""
    elf, cache = os.path.join(ROOT, 'orig', 'SLUS_201.74'), os.path.join(OUT, 'image.pickle')
    deps = [elf] + [os.path.join(ROOT, 'tools', f) for f in ('r5900.py', 'elf32.py', 'xmap.py')]
    if os.path.exists(cache) and all(os.path.getmtime(cache) > os.path.getmtime(d) for d in deps):
        with open(cache, 'rb') as f:
            return pickle.load(f)
    prog, xmap = Program(Elf32(elf)), Xmap(os.path.join(ROOT, 'orig', 'XMAP.TXT'))
    got = prog, xmap, xmap.names(prog)
    sys.setrecursionlimit(10000)
    with open(cache, 'wb') as f:
        pickle.dump(got, f)
    return got


def headers(path, seen):
    for h in re.findall(r'^\s*#include "([^"]+)"', open(path).read(), re.M):
        p = os.path.join(INC, h)
        if p not in seen and os.path.exists(p):
            seen.add(p)
            headers(p, seen)
    return seen


def stale(unit):
    src, obj = os.path.join(SRC, unit), os.path.join(OUT, unit[:-2] + '.o')
    return not os.path.exists(obj) or \
        max(map(os.path.getmtime, [src, *headers(src, set())])) >= os.path.getmtime(obj)


def show(prog, xmap, names, addr, name, obj, whole, only=None):
    """only: the word indexes that differ, when both sides are the same size."""
    a = diff.render(diff.target_side(prog, addr, names, xmap))
    b = diff.render(diff.current_side(obj, name))
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(a=a, b=b, autojunk=False).get_opcodes():
        if tag == 'equal' and not whole:
            continue
        if only is not None and not whole and i2 - i1 == j2 - j1 and not only & set(range(i1, i2)):
            continue                    # only the symbol names differ
        for k in range(max(i2 - i1, j2 - j1)):
            if only is not None and not whole and i2 - i1 == j2 - j1 and i1 + k not in only:
                continue
            l, r = (a[i1 + k] if i1 + k < i2 else ''), (b[j1 + k] if j1 + k < j2 else '')
            print('%4d %s %-46s | %s' % (i1 + min(k, i2 - i1), ' ' if tag == 'equal' else '*', l, r))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('what', nargs='*')
    ap.add_argument('-n', '--whole', action='store_true')
    ap.add_argument('-s', '--status', action='store_true', help='no diffs')
    ap.add_argument('-j', '--jobs', type=int, default=8)
    args = ap.parse_args()
    prog, xmap, names = image()
    where = {(n, f): a for a, (n, f) in names.items()}
    home = {}
    for (n, f) in where:
        home.setdefault(n, []).append(f)
    units, funcs = set(), set()
    for w in args.what:
        if w.endswith('.c'):
            units.add(w)
        else:
            funcs.add(w)
    todo = sorted(units | {f for n in funcs for f in home.get(n, []) if os.path.exists(os.path.join(SRC, f))}
                  if args.what else (f for f in os.listdir(SRC) if f.endswith('.c')))
    with ThreadPoolExecutor(args.jobs) as ex:
        logs = {u: (p, log) for u, p, log in ex.map(lambda u: compile_unit(u, FLAGS), filter(stale, todo))}
    now = {}
    for unit in todo:
        path, log = logs.get(unit, (os.path.join(OUT, unit[:-2] + '.o'), ''))
        if not path:
            print('FAIL %s does not compile' % unit)
            print('\n'.join(l for l in log.splitlines() if l.startswith('#'))[:3000])
            continue
        u = Unit(path, prog, xmap.addresses(unit))
        for n in u.in_order(prog, lambda n: where.get((n, unit))):
            if funcs and n not in funcs and unit not in units:
                continue
            a = where.get((n, unit))
            if a is None:
                continue
            size = prog.funcs[a]['size']
            bad, used, mine = u.compare(n, a, size)
            wrong = [] if bad else [k for k in used if u.bad_contents(k)]
            now[n] = 0 if not bad and not wrong else len(bad) or 1
            if args.what and (now[n] or n in funcs):
                print('%s %-36s %-12s %d of %d words, size %#x (image %#x) %s'
                      % ('FAIL' if now[n] else 'ok  ', n, unit, len(bad), size // 4, mine, size, ' '.join(wrong)))
                if bad and not args.status:
                    show(prog, xmap, names, a, n, path, args.whole,
                         {b[0] // 4 for b in bad} if mine == size else None)
    if not args.what:
        last = os.path.join(OUT, 'quick.json')
        old = json.load(open(last)) if os.path.exists(last) else {}
        for n in sorted(set(old) | set(now)):
            if bool(old.get(n, 1)) != bool(now.get(n, 1)):
                print('%s %s' % ('LOST ' if now.get(n, 1) else 'match', n))
        json.dump(now, open(last, 'w'))
        print('%d of %d match' % (sum(not v for v in now.values()), len(now)))


if __name__ == '__main__':
    main()
