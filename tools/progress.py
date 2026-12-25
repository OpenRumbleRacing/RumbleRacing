#!/usr/bin/env python3
"""Draw progress.svg (and progress.png if rsvg-convert is installed).

Runs tools/match.py and draws exactly what it reports.  The totals are the
functions and sizes in the link map.  Libraries and assembly files are not
counted, nor is code in src/ that this build does not have.
"""
import os
import re
import shutil
import subprocess
import sys
from html import escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xmap import Xmap

from versions import CURRENT, ROOT, SYMBOLS
MATCH, WIP, TODO = '#257de0', '#f47230', '#dcdcdc'
INK, MUTED, SURFACE = '#191919', '#666666', '#ffffff'
W, H, PAD = 1600, 1130, 40


def run_match():
    """-> {unit: {function: (state, size)}}"""
    r = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'match.py')],
                       capture_output=True, text=True)
    done = {}
    for line in r.stdout.splitlines():
        m = re.match(r'ok\*?\s+(\S+)\s+(\S+\.c)\s+(0x[0-9a-f]+)', line)
        state = MATCH
        if not m:
            m = re.match(r'FAIL (\S+)\s+(\S+\.c) .*\(image (0x[0-9a-f]+)\)', line)
            state = WIP
        if m:
            done.setdefault(m.group(2), {})[m.group(1)] = (state, int(m.group(3), 16))
    n = sum(map(len, done.values()))
    good = sum(s == MATCH for d in done.values() for s, _ in d.values())
    n += len(re.findall('no such function in the image', r.stdout))     # reported, but not drawn
    m = re.search(r'(\d+) of (\d+) functions byte-match', r.stdout)
    if not m or (good, n) != (int(m.group(1)), int(m.group(2))):
        sys.exit('could not account for every function match.py reported:\n'
                 + r.stdout[-2000:] + r.stderr[-2000:])
    return done


def squarify(items, x, y, w, h):
    """items: [(size, key)] largest first -> [(key, x, y, w, h)]"""
    out, items = [], list(items)
    scale = w * h / (sum(s for s, _ in items) or 1)
    items = [(s * scale, k) for s, k in items]

    def worst(row, side):
        t = sum(s for s, _ in row)
        return max(max(side * side * s / t / t, t * t / (side * side * s)) for s, _ in row)
    while items:
        side, row = min(w, h), [items.pop(0)]
        while items and worst(row + [items[0]], side) <= worst(row, side):
            row.append(items.pop(0))
        t = sum(s for s, _ in row) / side
        p = 0
        for s, k in row:
            out.append((k, x, y + p, t, s / t) if w >= h else (k, x + p, y, s / t, t))
            p += s / t
        if w >= h:
            x, w = x + t, w - t
        else:
            y, h = y + t, h - t
    return out


def main():
    done = run_match()
    files = {}
    for size, name, f in Xmap(SYMBOLS).game_functions().values():
        files.setdefault(f, {})[name] = (TODO, size)
    for f, d in done.items():
        files.setdefault(f, {}).update(d)

    count = lambda fs, st: sum(s == st for s, _ in fs.values())
    funcs = [v for fs in files.values() for v in fs.values()]
    nm, nf = sum(s == MATCH for s, _ in funcs), len(funcs)
    bm, bt = sum(z for s, z in funcs if s == MATCH), sum(z for _, z in funcs)
    full = [f for f, fs in files.items() if count(fs, MATCH) == len(fs)]

    o = []
    def rect(x, y, w, h, fill, title='', rx=0):
        t = '<title>%s</title>' % escape(title) if title else ''
        o.append('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" rx="%g" fill="%s">%s</rect>'
                 % (x, y, max(w, 0.6), max(h, 0.6), rx, fill, t))
    def text(x, y, s, size=14, fill=INK, weight=400, anchor='start'):
        o.append('<text x="%.1f" y="%.1f" font-size="%g" fill="%s" font-weight="%d" '
                 'text-anchor="%s">%s</text>' % (x, y, size, fill, weight, anchor, escape(s)))

    text(PAD, 58, 'Rumble Racing, %s: byte-matching progress' % CURRENT.title, 28, INK, 600)
    # headline numbers
    cw = (W - 2 * PAD - 2 * 40) / 3
    for i, (label, a, b, fmt) in enumerate((
            ('Functions matched', nm, nf, '{:,} of {:,}'),
            ('Files fully matched', len(full), len(files), '{:,} of {:,}'),
            ('Code matched, by size', bm / 1024, bt / 1024, '{:.1f} of {:.0f} KB'))):
        x = PAD + i * (cw + 40)
        text(x, 100, label, 15, MUTED)
        text(x, 142, '%.1f%%' % (100 * a / b), 38, INK, 600)
        text(x + cw, 142, fmt.format(a, b), 16, MUTED, 400, 'end')
        rect(x, 156, cw, 8, TODO, rx=4)
        rect(x, 156, max(cw * a / b, 8), 8, MATCH, rx=4)

    # treemap
    top, tw = 252, 1060
    text(PAD, 212, 'All game code', 18, INK, 600)
    text(PAD, 234, 'Each block is a source file and each cell a function, sized by code size', 14, MUTED)
    lx = PAD + tw
    for label, c in (('Not started', TODO), ('Written, not matching yet', WIP), ('Matched', MATCH)):
        lx -= len(label) * 7.1
        text(lx, 212, label, 14, MUTED)
        rect(lx - 20, 200, 14, 14, c, rx=3)
        lx -= 44
    size = lambda f: sum(z for _, z in files[f].values())
    blocks = squarify(sorted(((size(f), f) for f in files), reverse=True),
                      PAD, top, tw, H - top - 62)
    for f, x, y, w, h in blocks:
        fs = files[f]
        x, y, w, h = x + 1.5, y + 1.5, w - 3, h - 3
        head = 17 if w > len(f) * 5.9 and h > 30 else 0
        if head:
            text(x + 1, y + 12, f, 11.5, INK, 600 if f in full else 400)
        order = sorted(((z, n) for n, (_, z) in fs.items()), reverse=True)
        for n, a, b, c, d in squarify(order, x, y + head, w, h - head):
            st, z = fs[n]
            word = {MATCH: 'matched', WIP: 'written, not matching', TODO: 'not started'}[st]
            rect(a + .4, b + .4, c - .8, d - .8, st, '%s (%s), %d bytes, %s' % (n, f, z, word))

    # started files
    lx, lw = PAD + tw + 50, W - 2 * PAD - tw - 50
    text(lx, 212, 'Most complete files', 18, INK, 600)
    text(lx, 234, 'Functions matched, of all in the file', 14, MUTED)
    rows = sorted(done, key=lambda f: (-count(files[f], MATCH) / len(files[f]), f.lower()))
    more, rows = len(rows) - 32, rows[:32]
    step = min(30, (H - top - 90) / len(rows))
    bx, bw = lx + 118, lw - 118 - 66
    for i, f in enumerate(rows):
        y, fs = top + i * step, files[f]
        a, b, n = count(fs, MATCH), count(fs, WIP), len(fs)
        text(lx, y + step / 2 + 5, f, 14, INK, 600 if f in full else 400)
        rect(bx, y + step / 2 - 5, bw, 10, TODO, rx=3)
        if a:
            rect(bx, y + step / 2 - 5, bw * a / n, 10, MATCH, '%d matched' % a, rx=3)
        if b:
            rect(bx + bw * a / n + 2, y + step / 2 - 5, bw * b / n - 2, 10, WIP,
                 '%d not matching' % b, rx=3)
        text(lx + lw, y + step / 2 + 5, '%d/%d' % (a, n), 14, INK if f in full else MUTED,
             600 if f in full else 400, 'end')

    if more > 0:
        text(lx, top + len(rows) * step + 18, 'and %d more files started' % more, 14, MUTED)

    text(PAD, H - 26, 'Matched means compiled with the original compiler and identical to '
         'SLUS_201.74. Function names and sizes are from %s. ' % ('its link map' if CURRENT.name == 'proto' else CURRENT.symbols) +
         'Libraries and assembly files are not counted.', 13, MUTED)

    svg = os.path.join(ROOT, 'progress.svg' if CURRENT.name == 'proto' else 'progress-%s.svg' % CURRENT.name)
    with open(svg, 'w') as fh:
        fh.write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" '
                 'font-family="Helvetica Neue, Helvetica, Arial, sans-serif">\n' % (W, H, W, H))
        fh.write('<rect width="%d" height="%d" fill="%s"/>\n' % (W, H, SURFACE))
        fh.write('\n'.join(o) + '\n</svg>\n')
    print('functions %d/%d, files %d/%d (%s), bytes %d/%d'
          % (nm, nf, len(full), len(files), ', '.join(sorted(full)), bm, bt))
    if shutil.which('rsvg-convert'):
        subprocess.run(['rsvg-convert', '-z', '2', '-o', svg[:-3] + 'png', svg], check=True)
        print('wrote %s and its .png' % os.path.basename(svg))
    else:
        print('wrote ' + os.path.basename(svg) + ' (install librsvg for a PNG)')


if __name__ == '__main__':
    main()
