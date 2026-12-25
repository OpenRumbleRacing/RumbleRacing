#!/usr/bin/env python3
"""Search for a match by shuffling a function's source: the order of its local declarations,
and of neighbouring simple assignments.

    tools/permute.py [-t SECONDS] [-j JOBS] [-w] Name...

Tries variants until one matches or the time is up, then prints the best one's difference count.
-w writes a variant back into src/ if it matches, -b also if it is only closer than before.
"""
import argparse
import difflib
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from match import ROOT, FLAGS, Unit
from versions import BUILD, DEFINES
from quick import image

DECL = re.compile(r'^ {4,}(?!return\b|goto\b|else\b)(?:const |struct |volatile |static )*[A-Za-z_]\w*[ *]+[\w\[\]]+(?:(?:, \*?[\w\[\]]+)*| = [^;]*);$')
SIMPLE = re.compile(r'^ +[\w\->.\[\]]+ = [^;()]*;$')


def split(src, name):
    m = re.search(r'(?m)^[A-Za-z][^;{}#=]*\b%s\([^;{]*\)\n\{\n' % re.escape(name), src)
    end = src.index('\n}\n', m.end()) + 1
    return src[:m.end()], src[m.end():end].split('\n'), src[end:]


def variant(body, rng):
    body = body[:]
    n = 0
    while n < len(body) and DECL.match(body[n]):
        n += 1
    plain = [l for l in body[:n] if ' = ' not in l]
    init = [l for l in body[:n] if ' = ' in l]
    if rng.random() < 0.7:
        rng.shuffle(plain)
    elif len(plain) > 1:
        plain.insert(rng.randrange(len(plain)), plain.pop(rng.randrange(len(plain))))
    for l in init:                          # these stay in order among themselves
        plain.insert(rng.randrange(len(plain) + 1) if len(init) == 1 else len(plain), l)
    body[:n] = plain
    if rng.random() < 0.4:
        pairs = [i for i in range(n, len(body) - 1)
                 if SIMPLE.match(body[i]) and SIMPLE.match(body[i + 1]) and independent(body[i], body[i + 1])]
        for i in rng.sample(pairs, min(len(pairs), rng.randint(1, 2))):
            body[i], body[i + 1] = body[i + 1], body[i]
    return body


def independent(a, b):
    (l1, r1), (l2, r2) = (x.strip().rstrip(';').split(' = ', 1) for x in (a, b))
    names = lambda s: set(re.findall(r'\w+', s))
    if re.search(r'->|\[|\.', l1) and re.search(r'->|\[|\.', r2) or re.search(r'->|\[|\.', l2) and re.search(r'->|\[|\.', r1):
        return False
    return l1 != l2 and not (l1 in names(r2) | names(l2)) and not (l2 in names(r1) | names(l1))


def distance(u, name, addr, size):
    """The differing words; when the sizes differ, 1000 more than an edit distance over opcodes."""
    bad, _, mine = u.compare(name, addr, size)
    if mine == size:
        return len(bad)
    f = u.funcs[name]
    key = lambda w: w if w >> 26 in (0, 0x11, 0x12, 0x1C) and w >> 21 & 0x1F != 8 else w >> 16
    a = [key(u.prog.word(addr + o)) for o in range(0, size, 4)]
    b = [key(u.word(f.value + o)) for o in range(0, mine, 4)]
    same = sum(m.size for m in difflib.SequenceMatcher(a=a, b=b, autojunk=False).get_matching_blocks())
    return 1000 + max(len(a), len(b)) - same


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='+')
    ap.add_argument('-t', '--time', type=float, default=45)
    ap.add_argument('-j', '--jobs', type=int, default=8)
    ap.add_argument('-w', '--write', action='store_true')
    ap.add_argument('-b', '--best', action='store_true')
    args = ap.parse_args()
    prog, xmap, names = image()
    tmp = tempfile.mkdtemp(dir=BUILD)
    jobs = []
    for want in args.names:
        a, unit = next((a, f) for a, (n, f) in names.items() if n == want
                       and os.path.exists(os.path.join(ROOT, 'src', f)))
        jobs.append((want, a, unit, split(open(os.path.join(ROOT, 'src', unit)).read(), want)))
    best, first, stop, seen = {}, {}, time.time() + args.time, set()

    def score(want, a, unit, parts, body, k):
        d = os.path.join(tmp, str(k))
        os.makedirs(d, exist_ok=True)
        c, o = os.path.join(d, unit), os.path.join(d, 'x.o')
        if os.path.exists(o):
            os.remove(o)
        # what follows cannot change this function; the pointer keeps a static one from being dropped
        open(c, 'w').write(parts[0] + '\n'.join(body) + '\n}\nvoid *permute_keep = (void *)%s;\n' % want)
        subprocess.run([os.path.join('tools', 'mwcc.sh'), '-c', *FLAGS, *DEFINES, '-i', 'include',
                        '-o', os.path.relpath(o, ROOT), os.path.relpath(c, ROOT)], capture_output=True, cwd=ROOT)
        if not os.path.exists(o):
            return None
        u = Unit(o, prog, xmap.addresses(unit))
        return distance(u, want, a, prog.funcs[a]['size'])

    def worker(k):
        rng, i = random.Random(k), k
        while time.time() < stop:
            left = [j for j in jobs if best.get(j[0], (1,))[0]]
            if not left:
                return
            want, a, unit, parts = left[i % len(left)]
            i += 1
            base = best[want][1] if want in best and rng.random() < 0.5 else parts[1]
            body = variant(base, rng) if want in best else base
            key = want, '\n'.join(body)
            if want in best and key in seen:
                continue
            seen.add(key)
            n = score(want, a, unit, parts, body, k)
            if n is not None and (want not in best or n < best[want][0]):
                first.setdefault(want, n)
                best[want] = n, body

    with ThreadPoolExecutor(args.jobs) as ex:
        list(ex.map(worker, range(args.jobs)))
    shutil.rmtree(tmp)
    for want, a, unit, parts in jobs:
        n, body = best.get(want, (None, None))
        print('%-40s %s -> %s' % (want, first.get(want), n))
        if n is not None and n < first[want] and (args.best or n == 0 and args.write):
            path = os.path.join(ROOT, 'src', unit)
            now = split(open(path).read(), want)
            open(path, 'w').write(now[0] + '\n'.join(body) + now[2])
    print('%d variants' % len(seen))


if __name__ == '__main__':
    main()
