#!/usr/bin/env python3
"""Find the functions and data of a version without a link map, and write its symbols.txt.

    VERSION=release tools/findsyms.py [-v]

The prototype's map gives the names.  Its functions are paired with those of the other image:

  same    the code is equal except for the parts that the linker fills in
  like    similar code, at the right place between two pairs that are certain
  call    called at the same place by a pair whose code is equal

Then the calls and the data references of all pairs are compared, in changed functions only where the
code around them is equal.  A function that most calls contradict is dropped, and data gets an
address only if the references agree on it.  The output has the rows of a link map, so tools/xmap.py
reads both.  The last column says how a row was found, for `like` and `call` with the similarity;
`?` means that no call confirms it.

`fixed.txt` beside the output holds pairs found by hand, which win: `address name (file.c)` a line.
A name that the prototype does not have is a function that only this version has.
"""
import argparse
import bisect
import collections
import difflib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import versions
from elf32 import Elf32
from r5900 import Program
from xmap import Xmap

LOADS = {32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 46, 49, 55, 57, 63, 26, 27, 30, 31, 9, 25}
MIN_LIKE = 0.55         # least similarity of a `like` pair


def simm(w):
    return ((w & 0xFFFF) ^ 0x8000) - 0x8000


def references(prog, start, words):
    """-> {word index: (address, index of its lui or None)}: what `lui`/`addiu` pairs, loads and stores
    refer to.  An index added to the upper half (`lui; addu; lw`) is allowed for."""
    out, hi = {}, {}                        # hi: register -> (index of its lui, value)
    for i, w in enumerate(words):
        op, rs, rt, rd = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31
        if op in LOADS and rs == 28:
            out[i] = prog.gp + simm(w), None
        elif op in LOADS and rs in hi:
            a = hi[rs][1] + simm(w) & 0xFFFFFFFF
            if prog.base <= a < 0x2000000:
                out[i] = a, hi[rs][0]
        if op == 15:
            hi[rt] = i, (w & 0xFFFF) << 16
        elif op == 0 and w & 63 in (0x21, 0x2D):                        # addu, daddu
            src = hi.get(rs) or hi.get(rt)
            hi.pop(rd, None)
            if src:
                hi[rd] = src
        elif op in (0, 28):
            hi.pop(rd, None)
        elif 8 <= op < 15 or op in (24, 25, 26, 27, 30, 55) or 32 <= op < 40 or op in (16, 17, 18) and rs < 4:
            hi.pop(rt, None)
        elif op == 3:
            # its delay slot still sees the registers; the callee then changes them
            for r in list(hi):
                if (r < 16 or r > 23) and not (i + 1 < len(words) and words[i + 1] >> 21 & 31 == r):
                    del hi[r]
    return out


class Func:
    def __init__(self, prog, start, size, name=None, file=None):
        self.start, self.size, self.name, self.file = start, size, name, file
        self.words = [prog.word(start + o) for o in range(0, size, 4)]
        self.refs = {}          # word index -> ('call' | 'data', address)
        key = list(self.words)
        for i, (a, j) in references(prog, start, self.words).items():
            self.refs[i] = 'data', a
            key[i] &= 0xFFFF0000
            if j is not None:
                key[j] &= 0xFFFF0000
        for i, w in enumerate(self.words):
            if w >> 26 in (2, 3):
                a = (start & 0xF0000000) | (w & 0x3FFFFFF) << 2
                if w >> 26 == 3 or not start <= a < start + size:
                    self.refs[i] = 'call', a
                    key[i] = w >> 26 << 26
                else:
                    key[i] = w >> 26 << 26 | (a - start) >> 2
        self.key = tuple(key)
        # For similarity: the operation and the registers' kind, not immediates or register numbers.
        self.shape = tuple((w >> 26, w & 63 if w >> 26 in (0, 28) else w >> 21 & 31 if w >> 26 in (16, 17, 18) else
                            w & 0xFFFF if w >> 26 in (13, 15) and w & 0xFFFF > 0x3000 else 0) for w in self.words)
        self.bag = collections.Counter(self.shape)


def split(prog, known=()):
    """The functions of an image without a map, in order.

    One ends at the first `jr $ra` that no branch jumps past.  A branch over the next function
    that something calls is not one: the word is data or was decoded wrongly."""
    out, a, end = [], prog.base, prog.base + prog.size

    def ended(t):                               # the code before t is over: padding, a return or a jump
        return not prog.word(t - 4) or prog.word(t - 8) >> 26 == 2 or prog.word(t - 8) == 0x03E00008

    # A lone word behind the code may be data that looks like a call.
    code_end = max(t for t, n in prog.callers.items() if n > 1 and a <= t < end and ended(t))
    early = {(w & 0x3FFFFFF) << 2 for w in map(prog.word, range(a, code_end, 4)) if w >> 26 == 3}
    starts = {t for t in prog.callers if t in early or t - 8 < a or ended(t)} | set(known)
    for t, _ in references(prog, a, [prog.word(b) for b in range(a, end, 4)]).values():
        if a < t < end and t % 8 == 0:              # a function whose address is taken
            back = next((c for c in range(t - 4, max(t - 20, a), -4) if prog.word(c)), t - 4)
            before = prog.word(back), prog.word(back - 4), prog.word(t - 8)
            if 0x03E00008 in before or any(w >> 26 == 2 for w in before[:2]):       # a return or a tail jump
                starts.add(t)
    starts = sorted(starts) + [end]

    def begins(t):
        return t in prog.callers or (prog.base + 8 <= t < end and t % 8 == 0 and
                                     (not prog.word(t - 4) or prog.word(t - 8) == 0x03E00008))

    while a < end:
        if not prog.word(a):
            a += 4
            continue
        stop = starts[bisect.bisect_right(starts, a)]
        far, b, size = a, a, 0
        while b < stop:
            w = prog.word(b)
            if w == 0x03E00008 and far <= b:            # jr $ra
                size = min(b + 8, stop) - a
                break
            op = w >> 26
            if op in (1, 4, 5, 6, 7, 20, 21, 22, 23) or op in (16, 17, 18) and w >> 21 & 31 == 8:
                t = b + 4 + simm(w) * 4
                if a <= t < stop:
                    far = max(far, t)
            elif op == 2 and a <= (w & 0x3FFFFFF) << 2 < stop:
                far = max(far, (w & 0x3FFFFFF) << 2)
            elif op == 2 and far <= b and begins((w & 0x3FFFFFF) << 2):                 # a tail call
                size = min(b + 8, stop) - a
                break
            b += 4
        if not size and a in prog.callers and stop in known:    # it never returns: only the next start ends it
            b = next(b for b in range(stop - 4, a, -4) if prog.word(b))
            op = prog.word(b) >> 26
            size = min(b + (8 if op in (1, 2, 3, 4, 5, 6, 7) else 4), stop) - a
        if size:
            out.append(Func(prog, a, size))
        a = a + size if size else stop
    return out


def similar(a, b):
    n = len(a.shape) + len(b.shape)
    if 2 * min(len(a.shape), len(b.shape)) / n < 0.4:
        return 0.0
    if 2 * sum((a.bag & b.bag).values()) / n < MIN_LIKE:
        return 0.0
    return difflib.SequenceMatcher(None, a.shape, b.shape, autojunk=False).ratio()


def increasing(pairs):
    """The longest subsequence of (i, j), sorted by i, in which j rises too."""
    tails, back, at = [], {}, []
    for i, j in pairs:
        k = bisect.bisect_left(tails, j)
        tails[k:k + 1] = [j]
        at[k:k + 1] = [(i, j)]
        back[i, j] = at[k - 1] if k else None
    out, p = [], at[-1] if at else None
    while p:
        out.append(p)
        p = back[p]
    return out[::-1]


def align(A, B, score):
    """Pairs of indexes, in order on both sides, with the highest total score."""
    n, m = len(A), len(B)
    best = [[0.0] * (m + 1) for _ in range(n + 1)]
    s = [[score(a, b) for b in B] for a in A]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            take = s[i][j] - 0.4 + best[i + 1][j + 1] if s[i][j] >= MIN_LIKE else -1.0
            best[i][j] = max(take, best[i + 1][j], best[i][j + 1])
    out, i, j = [], 0, 0
    while i < n and j < m:
        if best[i][j] == best[i + 1][j]:
            i += 1
        elif best[i][j] == best[i][j + 1]:
            j += 1
        else:
            out.append((i, j, s[i][j]))
            i, j = i + 1, j + 1
    return out


def common(a, b):
    """Pairs of word indexes at which two functions have the same code around them."""
    if a.key == b.key:
        return [(k, k) for k in a.refs if k in b.refs]
    out = []
    for i, j, n in difflib.SequenceMatcher(None, a.shape, b.shape, autojunk=False).get_matching_blocks():
        if n >= 5:
            out += [(k, k - i + j) for k in range(i, i + n) if k in a.refs and k - i + j in b.refs]
    return out


def pair(old, new, fixed):
    """-> {index in old: (index in new, how)}"""
    where = [collections.defaultdict(list) for _ in range(2)]
    for side, fs in zip(where, (old, new)):
        for i, f in enumerate(fs):
            side[f.key].append(i)
    unique = [(v[0], where[1][k][0]) for k, v in where[0].items()
              if len(k) >= 6 and len(v) == 1 and len(where[1].get(k, ())) == 1]
    pins = set(fixed.values())
    unique = [(i, j) for i, j in unique if i not in fixed and j not in pins] + list(fixed.items())
    order = increasing(sorted(unique))
    got = {i: (j, 'same') for i, j in order}
    edges = [(-1, -1)] + order + [(len(old), len(new))]
    used = {j for _, j in unique}
    moved = {i: j for i, j in unique if i not in got}
    for (i0, j0), (i1, j1) in zip(edges, edges[1:]):
        I = [i for i in range(i0 + 1, i1) if i not in moved]
        J = [j for j in range(j0 + 1, j1) if j not in used]
        if not I or not J:
            continue
        for x, y, s in align(I, J, lambda i, j: 1.0 if old[i].key == new[j].key else min(similar(old[i], new[j]), 0.999)):
            got[I[x]] = J[y], 'same' if s == 1.0 else 'like %.2f' % s
    got.update((i, (j, 'same')) for i, j in moved.items())
    got.update((i, (j, 'fixed')) for i, j in fixed.items())
    return got


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-v', '--verbose', action='store_true')
    args = ap.parse_args()
    if versions.CURRENT.name == 'proto':
        sys.exit('the prototype has a link map; use VERSION=release')
    pelf, pmap, _ = versions.paths(versions.VERSIONS['proto'])
    P, X, Q = Program(Elf32(pelf)), Xmap(pmap), Program(Elf32(versions.ELF))
    old = [Func(P, a, z, n, f) for a, (z, n, f) in sorted(X.functions().items())]
    fixed, extra, path = {}, {}, os.path.join(os.path.dirname(versions.SYMBOLS), 'fixed.txt')
    lines = re.findall(r'^\s*(\w+)\s+(\S+)\s+\((.+?)\)', open(path).read(), re.M) if os.path.exists(path) else []
    new = split(Q, [int(m[0], 16) for m in lines])
    iold, inew = {f.start: i for i, f in enumerate(old)}, {f.start: i for i, f in enumerate(new)}
    named, starts = {(f.name, f.file): i for i, f in enumerate(old)}, {f.start: j for j, f in enumerate(new)}
    for at, name, file in lines:
        j = starts.get(int(at, 16))
        if j is None:
            sys.exit('%s: no function starts at %s' % (path, at))
        if (name, file) in named:
            fixed[named[name, file]] = j
        else:
            extra[j] = name, file               # only in this version
    got = pair(old, new, fixed)

    # Calls: pairs must call pairs.  Equal code counts three times as much as changed code.
    for turn in range(20):
        votes = collections.defaultdict(collections.Counter)
        for i, (j, how) in got.items():
            for k, l in common(old[i], new[j]):
                (kind, a), (kind2, b) = old[i].refs[k], new[j].refs[l]
                if kind == kind2 and a in iold and b in inew:       # called, or its address taken
                    votes[iold[a]][inew[b]] += 3 if old[i].key == new[j].key else 1
        taken, change = {j: i for i, (j, _) in got.items()}, 0
        for i, v in votes.items():
            if i in fixed:
                continue
            # What another function has at least as many calls for is not free.
            free = {j: n for j, n in v.items() if taken.get(j, i) == i or votes.get(taken[j], {}).get(j, 0) < n}
            if not free:
                continue
            j = max(free, key=lambda j: (free[j], old[i].key == new[j].key, got.get(i, (None,))[0] == j))
            n, equal, rival = free[j], old[i].key == new[j].key, taken.get(j, i)
            if got.get(i, (None,))[0] == j or n * 3 <= sum(free.values()) * 2 or n < 2:
                continue
            if rival != i:
                if rival in fixed or not equal and old[rival].key == new[j].key:
                    continue
                got.pop(rival, None)
            if not equal and similar(old[i], new[j]) < 0.3 and n < 6:
                continue
            got[i] = j, 'same' if old[i].key == new[j].key else 'call %.2f' % similar(old[i], new[j])
            taken[j] = i
            change += 1
        if not change:
            break
    against = {i for i, v in votes.items() if i in got and i not in fixed and v[got[i][0]] * 2 < max(v.values())}
    for i in against:
        del got[i]
    for i, (j, how) in list(got.items()):
        if how[:4] in ('like', 'call') and votes.get(i, {}).get(j, 0) < 1:
            got[i] = j, how + ' ?'

    # Data: the same instruction in both, so the same object.
    seen, starts = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
    for i, (j, how) in got.items():
        if how.endswith('?'):
            continue
        for k, l in common(old[i], new[j]):
            (kind, a), (kind2, b) = old[i].refs[k], new[j].refs[l]
            s = kind == kind2 == 'data' and X.find(a)
            if s and s.name[0] not in '@$.':
                seen[s][b - (a - s.addr), old[i].key == new[j].key] += 1
                if a == s.addr:
                    starts[s][b] += 1
    data, unsure = {}, 0
    for s, both in seen.items():
        v = collections.Counter()
        for (a, equal), n in both.items():          # changed code counts only without better evidence
            if equal or not any(e for _, e in both):
                v[a] += n
        a, n = v.most_common(1)[0]
        b, m = starts[s].most_common(1)[0] if starts[s] else (0, 0)
        if m > 1 and m >= 0.8 * sum(starts[s].values()):    # a member can move, the start of the object cannot
            data[s] = b
        elif n >= 0.8 * sum(v.values()):
            data[s] = a
        else:
            unsure += 1
    # Two objects of the prototype cannot be at one address here.
    count = collections.Counter(data.values())
    unsure += sum(count[a] > 1 for a in data.values())
    data = {s: a for s, a in data.items() if count[a] == 1}

    got = {i: v for i, v in got.items() if v[0] not in extra or i in fixed}
    rows = [(new[j].start, new[j].size, 'text', old[i].name, old[i].file, how) for i, (j, how) in got.items()]
    rows += [(new[j].start, new[j].size, 'text', n, f, 'fixed, not in the prototype') for j, (n, f) in extra.items()]
    at = sorted(set(data.values()))
    for s, a in data.items():
        k = bisect.bisect_right(at, a)
        size = min(s.size, at[k] - a) if k < len(at) else s.size
        rows.append((a, size, s.section, s.name, s.file, 'data'))
    head = ('# Symbols of the %s, sha1 %s.\n# Written by tools/findsyms.py: found by comparison with the prototype, '
            'not from a link map.\n' % (versions.CURRENT.title, versions.CURRENT.sha1))
    os.makedirs(os.path.dirname(versions.SYMBOLS), exist_ok=True)
    with open(versions.SYMBOLS, 'w') as f:
        f.write(head)
        for a, z, sec, n, u, how in sorted(rows):
            f.write('  %08X %08X .%s\t%s\t(%s)\t; %s\n' % (a, z, sec, n, u, how))

    game = lambda f: f.file.endswith('.c')
    kinds = collections.Counter((game(old[i]), h.split()[0]) for i, (_, h) in got.items())
    total = collections.Counter(map(game, old))
    print('%d functions found in this image; the prototype has %d' % (len(new), len(old)))
    for g, label in ((True, 'game'), (False, 'libraries')):
        print('  %-9s: %d same, %d like, %d by calls, %d of %d not found' % (
            label, kinds[g, 'same'], kinds[g, 'like'], kinds[g, 'call'],
            total[g] - sum(n for (x, _), n in kinds.items() if x == g), total[g]))
    print('  not in the prototype: %d functions, %d bytes' % (
        len(new) - len(got), sum(f.size for j, f in enumerate(new) if j not in {j for j, _ in got.values()})))
    left = [f for j, f in enumerate(new) if j not in extra and j not in {j for j, _ in got.values()}]
    print('  without a name: %d functions, %d bytes' % (len(left), sum(f.size for f in left)))
    if args.verbose:
        for f in left:
            print('    %08X %5d bytes' % (f.start, f.size))
    print('  game functions that no call confirms: %d; dropped because calls contradict them: %d'
          % (sum(h.endswith('?') for i, (_, h) in got.items() if game(old[i])), len(against)))
    print('data: %d symbols, %d with references that disagree' % (len(data), unsure))
    if args.verbose:
        lost = collections.defaultdict(list)
        for i, f in enumerate(old):
            if i not in got and game(f):
                lost[f.file].append(f.name)
        for f, ns in sorted(lost.items()):
            print('  not found in %s: %s' % (f, ' '.join(ns)))


if __name__ == '__main__':
    main()
