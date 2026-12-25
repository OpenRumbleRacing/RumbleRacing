#!/usr/bin/env python3
"""Insert functions into src/, each at its place in link order.

    tools/addfuncs.py BATCH [--replace]

BATCH is C text split into units by lines `### File.c`.  Anything before a
unit's first function (includes, externs, structs) goes before the file's code.  A
comment directly above a function stays with it, after the generated
address/size line.  Existing functions are left alone unless --replace.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_src
from xmap import Xmap

FUNC = re.compile(r'((?:^/\*(?:(?!\*/).)*?\*/\n)?)^((?![\s#/}])[^\n;={]*?\b(\w+)\([^;{]*?\)\n\{.*?^\}\n)', re.M | re.S)


def main():
    text = open(sys.argv[1]).read()
    replace = '--replace' in sys.argv
    xmap = Xmap(os.path.join(gen_src.ROOT, 'orig', 'proto', 'XMAP.TXT'))
    order = {}
    for s in sorted(xmap.text, key=lambda s: s.addr):
        order.setdefault(s.file, []).append(s.name)
    at = {(n, f): (a, z) for a, (z, n, f) in xmap.functions().items()}
    added = 0
    for part in re.split(r'^### *', text, flags=re.M)[1:]:
        f, body = part.split('\n', 1)
        body = re.sub(r'\n+\Z', '\n', body)
        path = os.path.join(gen_src.SRC, f)
        src = open(path).read()
        i = src.find(gen_src.BEGIN)
        src, tail = (src[:i], src[i:]) if i >= 0 else (src, '')
        src = src.rstrip('\n') + '\n'
        fns = list(FUNC.finditer(body))
        decl = body[:fns[0].start()] if fns else body
        if decl.strip():
            incs = [m.group(0) for m in re.finditer(r'^#include[^\n]*\n', decl, re.M)]
            decl = re.sub(r'^#include[^\n]*\n', '', decl, flags=re.M).strip('\n')
            k = max([m.end() for m in re.finditer(r'^#include[^\n]*\n', src, re.M)] or [0])
            src = src[:k] + ''.join(i for i in incs if i not in src) + src[k:]
            first = FUNC.search(src)
            k = first.start() if first else len(src)
            if decl:
                src = src[:k].rstrip('\n') + '\n\n' + decl + '\n\n' + src[k:]
        for m in fns:
            note, code, name = m.groups()
            have = [h for h in FUNC.finditer(src)]
            old = next((h for h in have if h.group(3) == name), None)
            if old:
                if replace:
                    src = src[:old.start(2)] + code + src[old.end():]
                continue
            if (name, f) not in at:
                sys.exit('%s: %s is not in the link map' % (f, name))
            a, z = at[name, f]
            head = '/* 0x%08X, 0x%X bytes.' % (a, z)
            head += '  ' + note[2:].lstrip() if note else ' */\n'
            stub = next((h for h in gen_src.STUB.finditer(src) if h.group(1) == name), None)
            if stub:
                src = src[:stub.start()] + head + code + '\n' + src[stub.end():]
                added += 1
                continue
            names = order.get(f, [])
            pos = names.index(name)
            nxt = next((h for h in have if h.group(3) in names and names.index(h.group(3)) > pos), None)
            block = head + code
            if nxt:
                src = src[:nxt.start()] + block + '\n' + src[nxt.start():]
            else:
                src = src.rstrip('\n') + '\n\n' + block
            added += 1
        open(path, 'w').write(src + '\n' + tail)
    print('%d functions added' % added)
    gen_src.main()


if __name__ == '__main__':
    main()
