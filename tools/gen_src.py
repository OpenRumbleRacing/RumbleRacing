#!/usr/bin/env python3
"""Create a file in src/ for every source file the link map names, with a place in it
for every function and global of that file.

    tools/gen_src.py

A function that is not written gets a STUB(...) in link order, which goes away once
the function exists.  Globals the file does not define get a GLOBAL(...) in a block at
its end.  Both come from types.h, and generate nothing unless BUILD_STUBS is defined.

Safe to re-run: code and existing stubs are never touched, only the block of globals
is rewritten.  A signature or type is what src/ or include/ already declares; without a
declaration it is unknown, shown as `void Name()` or `u8 name[size]`.  Prebuilt library archives and the
start-up object CRT0.O are not source files of the game and are left out.
"""
import os
import re
import sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xmap import Xmap

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')
INCLUDE = os.path.join(ROOT, 'include')
BEGIN = '/* ---- globals of this file in the link map (tools/gen_src.py) ---- */\n'
STUB = re.compile(r'^/\* 0x\w+, 0x\w+ bytes\.  Not written yet\.[^\n]*\*/\nSTUB\([^;]*?\b(\w+)\([^;]*\)\);\n\n?', re.M)
FUNCTION = re.compile(r'^(?![\s#])[^\n;{}=]*?\b(\w+)\([^;{]*\)\s*\{.*?^\}\n', re.M | re.S)
PROTO = re.compile(r'^(?!return\b|typedef\b|STUB\b|GLOBAL\b)((?:\w+[ \t*]+)+)(\w+)(\([^;{}]*?\));', re.M)
EXTERN = re.compile(r'^extern\s+([^;{}]*?\b(\w+)(?:\)\([^;]*\)|(?:\[[^\]]*\])*));', re.M)
PLAIN = {'void', 'char', 'int', 'const', 'unsigned', 'signed', 'short', 'long', 'float',
         'u8', 's8', 'u16', 's16', 'u32', 's32', 'u64', 's64', 'f32'}
SOURCE = re.compile(r'found in (\S+\.(?:c|s|dsm))\s*$')


def defined(text):
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return set(re.findall(r'^(?![\s#])[^\n;{}=]*?\b(\w+)\([^;{]*\)\s*\{', text, re.M))


def strip_comments(text):
    """Blank them, so that positions stay the same."""
    return re.sub(r'"(?:\\.|[^"\\\n])*"|/\*.*?\*/', lambda m: m.group(0) if m.group(0)[0] == '"'
                  else re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)


def in_scope(text, seen):
    """text and every header it includes."""
    out = [text]
    for h in re.findall(r'^\s*#include "([^"]+)"', text, re.M):
        p = os.path.join(INCLUDE, h)
        if p not in seen and os.path.exists(p):
            seen.add(p)
            out.append(in_scope(open(p).read(), seen))
    return '\n'.join(out)


def prototypes(text):
    out = {}
    for ret, name, args in PROTO.findall(strip_comments(text)):
        ret = re.sub(r'\b(?:STATIC|static|extern|inline)\b\s*', '', ret)
        ret = re.sub(r'\s+', ' ', ret).strip()
        if ret and ret != 'else':
            sep = '' if ret.endswith('*') else ' '
            out.setdefault(name, ret + sep + name + re.sub(r'\s+', ' ', args))
    return out


def plain(proto):
    """True if it names only basic types, so that it compiles in any file."""
    ret, args = proto[:-1].split('(', 1)
    words = set(re.findall(r'\w+', ret)[:-1])
    for a in args.split(','):
        w = re.findall(r'\w+', a)
        words |= set(w if len(w) < 2 else w[:-1])
    return words <= PLAIN and '...' not in proto


def externs(text):
    """{name: declaration} for the variables that text declares, one to a declaration."""
    out = {n: 'struct %s %s' % (tag, n)
           for tag, n in re.findall(r'^extern struct (\w+) \{.*?^\} (\w+);', text, re.M | re.S)}
    for decl, name in EXTERN.findall(text):
        decl = ' '.join(decl.split())
        if ',' in decl and '(' not in decl:
            first, *rest = re.split(r',\s*', decl)
            kind = re.match(r'(.*?\w)[\s*]+\w+(?:\[[^\]]*\])*$', first).group(1)
            for d in [first[len(kind):].strip()] + rest:
                out[re.search(r'\w+', d).group(0)] = kind + ' ' + d
        else:
            out[name] = decl
    return out


def after_endif(text, pos):
    """pos, or the end of the #if block that it is in."""
    depth = 0
    for m in re.finditer(r'^#\s*(if|endif)\w*[^\n]*\n', text, re.M):
        if m.start() >= pos and depth == 0:
            break
        depth += 1 if m.group(1) == 'if' else -1
        if m.start() >= pos and depth == 0:
            return m.end()
    return pos


def add_stubs(body, syms, x, foreign):
    """body with a stub for each function it lacks, and none for those it has."""
    have = defined(body)
    body = STUB.sub(lambda m: '' if m.group(1) in have else m.group(0), body)
    names = [s.name for s in syms]
    own = prototypes(in_scope(body, set()))
    for k, s in enumerate(syms):
        bare = strip_comments(body)
        ends = {m.group(1): m.end() for m in FUNCTION.finditer(bare)}
        ends.update((m.group(1), m.start() + len(m.group(0).rstrip('\n')) + 1) for m in STUB.finditer(body))
        if s.name in ends or s.name in have:
            continue
        proto = own.get(s.name)
        if not proto and plain(foreign.get(s.name, '...()')):
            proto = foreign[s.name]
        stub = '/* 0x%08X, 0x%X bytes.  Not written yet.%s */\nSTUB(%s%s);\n' % (
            s.addr, s.size, '' if proto else '  Signature unknown.',
            'STATIC ' if x.is_static(s.name) else '', proto or 'void %s()' % s.name)
        before = next((ends[n] for n in reversed(names[:k]) if n in ends), None)
        after = [m for m in FUNCTION.finditer(bare) if m.group(1) in names[k + 1:]]
        if before is not None:
            at = after_endif(bare, before)
            body = body[:at].rstrip('\n') + '\n\n' + stub + '\n' + body[at:].lstrip('\n')
        elif after:
            at = after[0].start()
            depth = [m.group(1) for m in re.finditer(r'^#\s*(if|endif)', bare[:at], re.M)]
            if depth.count('if') > depth.count('endif'):
                at = bare.rindex('\n#if', 0, at) + 1
            note = re.search(r'/\*(?:(?!\*/).)*\*/\n\Z', body[:at], re.S)
            at = note.start() if note else at
            body = body[:at].rstrip('\n') + '\n\n' + stub + '\n' + body[at:]
        else:
            body = body.rstrip('\n') + '\n\n' + stub
    return body.rstrip('\n') + '\n'


def globals_block(body, data):
    """The file's globals that it does not define itself."""
    bare = strip_comments(body)
    own = externs(strip_comments(in_scope(body, set())))
    out, seen = [], set()
    for s in sorted(data, key=lambda s: s.addr):
        if not s.size or '@' in s.name or '$' in s.name or s.name in seen or not s.name.isidentifier():
            continue                    # literals, and statics inside a function
        seen.add(s.name)
        if re.search(r'^(?!extern\b|GLOBAL\b)[A-Za-z_][^\n;(){}=]*\b%s\b[\w\[\]\s*+-]*[;={]' % s.name, bare, re.M):
            continue
        decl = own.get(s.name) or '%su8 %s[0x%X]' % ('const ' if s.section == 'rodata' else '', s.name, s.size)
        out.append('GLOBAL(%s);  /* 0x%08X, 0x%X bytes, .%s */\n' % (decl, s.addr, s.size, s.section))
    return '\n' + BEGIN + ''.join(out) if out else ''


def main():
    path = os.path.join(ROOT, 'orig', 'proto', 'XMAP.TXT')
    x = Xmap(path)
    files, vu = set(), defaultdict(list)
    for line in open(path, errors='replace'):
        m = SOURCE.search(line)
        if m:
            files.add(m.group(1))
            s = re.match(r'\s*\d+\]\s+(\w\S*) \((\w+),', line)
            if s and m.group(1).endswith(('.dsm', '.s')) and s.group(1) not in vu[m.group(1)]:
                vu[m.group(1)].append(s.group(1))
    lib = {s.file for s in x.text + x.data if ' ' in s.file.strip()}
    files |= {s.file for s in x.text + x.data
              if s.file not in lib and s.file.endswith(('.c', '.s', '.dsm'))}
    foreign = {}
    for d in (INCLUDE, SRC):
        for n in sorted(os.listdir(d)):
            if n.endswith(('.c', '.h')):
                for k, v in prototypes(open(os.path.join(d, n)).read()).items():
                    foreign.setdefault(k, v)
    stubs = count = 0
    new = 0
    for f in sorted(files):
        p = os.path.join(SRC, f)
        if not f.endswith('.c'):
            if not os.path.exists(p):
                new += 1
                c = '#' if f.endswith('.s') else ';'
                kind = 'EE assembly' if f.endswith('.s') else 'VU microcode'
                with open(p, 'w') as fh:
                    fh.write('%s %s -- %s, not written yet.  Symbols in the link map:\n%s\n'
                             % (c, f, kind, c))
                    fh.writelines('%s   %s\n' % (c, n) for n in vu[f])
            continue
        if os.path.exists(p):
            text = open(p).read()
        else:
            new += 1
            text = '#include "types.h"\n'
        i = text.find(BEGIN)
        body = (text[:i] if i >= 0 else text).rstrip('\n') + '\n'
        body = re.sub(r'\n+/\* Data only:[^\n]*\*/\n', '\n', body)
        syms = sorted((s for s in x.by_file.get(f, []) if s.size), key=lambda s: s.addr)
        body = add_stubs(body, syms, x, foreign)
        stubs += len(STUB.findall(body))
        block = globals_block(body, [s for s in x.data if s.file == f])
        count += block.count('GLOBAL(')
        if not syms and not block and 'nothing in the map' not in body:
            body += '\n/* The map has nothing of this file. */\n'
        body += block
        with open(p, 'w') as fh:
            fh.write(body)
    print('%d source files in the map, %d created; %d stubs, %d globals' % (len(files), new, stubs, count))


if __name__ == '__main__':
    main()
