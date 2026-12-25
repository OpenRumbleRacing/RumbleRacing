"""Test cases for tools/equiv.py derived from C prototypes.

A hand-written @case in equiv.py always wins; this covers everything else.
Arguments come from the prototype: a pointer gets a random object, the rest
random words.  The original then runs once with provenance tracking, and when
it follows a value that is not a usable address, the word that value came from
(an argument, a global, a field) is given a fresh object, or a small number if
it was used as an index.  That repeats until the original runs clean; both
sides are then compared from that state, as for any other case.

A function whose original cannot be brought to run (or that takes or returns
64-bit values, which clang's o32 passes differently) is reported as NOTEST.
"""
import glob
import os
import re

from r5900 import BRANCHES

M32 = 0xFFFFFFFF
STACK_LO, STACK_HI = 0x003E0000, 0x003F0040
HEAL, RETURNS = 0x00320000, 0x00360000  # arenas for healed objects, hook results
GENERIC = 0x003FF040                    # stand-in for an unknown function pointer
BSS = 0x001F7600
OBJECT = 0x1400

PROTO = re.compile(r'^(?!\s|#|/|typedef|return|else|case)((?:[\w ]|\*)+?[\s*])(\w+)\(([^;{}]*?)\)\s*[;{]',
                   re.M | re.S)


def kind(decl):
    """Compared-as kind of one parameter: see Machine.describe."""
    t = decl.strip()
    if '(*' in t or '*' in t or '[' in t:
        return 's' if re.match(r'(const )?char \*', t) and 'const' in t else 'i'
    if re.match(r'(const )?f32\b', t):
        return 'd'
    if re.match(r'(s|u)64\b', t):
        return 'L'
    if re.match(r'(s|u)8\b', t):
        return 'B' if t[0] == 's' else 'b'
    if re.match(r'(s|u)16\b', t):
        return 'h'
    return 'i'


def prototypes(src, include):
    """-> {name: (return kind or None, kinds, is pointer per parameter)}"""
    return declared(sorted(glob.glob(os.path.join(include, '*.h'))) + sorted(glob.glob(os.path.join(src, '*.c'))))


def declared(paths):
    out = {}
    for path in paths:
        text = re.sub(r'/\*.*?\*/', '', open(path).read(), flags=re.S)
        for m in PROTO.finditer(text):
            ret = re.sub(r'\b(STATIC|static|inline|extern)\b', '', m[1]).strip()
            args = [] if m[3].strip() in ('', 'void') else m[3].split(',')
            if any('...' in a for a in args):
                continue
            rk = None if ret == 'void' else 'p' if ret.endswith('*') else kind(ret)
            out[m[2]] = (rk, ''.join(kind(a) for a in args), ['*' in a or '[' in a for a in args])
    return out


def word(rng):
    return rng.choice((0, 1, 2, 3, M32, rng.randrange(20), rng.randrange(20),
                       0x3F000000 + rng.randrange(0x1000000),       # singles, .5 to 2
                       rng.getrandbits(32)))


def fill(e, a, n):
    for o in range(0, n, 4):
        e.poke(a + o, word(e.rng))


def result(rk):
    """Effect for a hooked call, by its return kind."""
    def effect(ctx, m, *args):
        if rk is None:
            return 0
        if rk == 'p':
            if not ctx.infallible and ctx.rng.random() < .25:
                return 0
            a, ctx.top = ctx.top, ctx.top + OBJECT
            return a
        v = word(ctx.rng)
        if rk == 'B':
            return ((v & 0xFF) ^ 0x80) - 0x80
        return v & 0xFF if rk == 'b' else v & 0x7FFF if rk == 'h' else v
    return effect


class Heal(Exception):
    pass


def tracer(Machine):
    class Tracer(Machine):
        """Knows which argument, memory word or call each register came from.
        An origin is (where, shifted): shifted ones were scaled, so an index."""

        def __init__(self, mem):
            super().__init__(mem)
            self.src = [frozenset()] * 32
            self.shadow = {}

        def call_hook(self, pc):
            super().call_hook(pc)
            self.src[2] = frozenset({('ret', False)})

        def step(self, w, pc, npc):
            op, rs, rt, rd, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
            mem = op in (0x1E, 0x1F) or op >= 0x20
            ea = (self.r[rs] + ((w & 0xFFFF) ^ 0x8000) - 0x8000) & M32
            s = self.src
            if mem and ea < 0x100000:
                raise Heal(s[rs], 'data')
            if op == 0 and fn in (8, 9) and rs != 31 and \
                    not (0x100000 <= self.r[rs] < 0x1E0000 or self.r[rs] in self.hooks):
                raise Heal(s[rs], 'jump')
            try:
                out = super().step(w, pc, npc)
            except RuntimeError as err:
                if mem and str(err).startswith('bad'):
                    raise Heal(s[rs], 'data')
                raise
            if mem:
                if op in (0x1F, 0x28, 0x29, 0x2B, 0x3F):
                    self.shadow[ea] = s[rt]
                elif op < 0x28 or op in (0x1E, 0x37):
                    s[rt] = self.shadow.get(ea) or frozenset({(ea, False)})
            elif op == 0:
                if fn in (0, 0x38, 0x3C, 2, 3):
                    s[rd] = frozenset((o, True) for o, _ in s[rt])
                elif fn in (0x20, 0x21, 0x22, 0x23, 0x25, 0x2D, 0x0A, 0x0B):
                    s[rd] = s[rs] | s[rt]
                else:
                    s[rd] = frozenset((o, True) for o, _ in s[rs] | s[rt])
            elif op == 0x1C:
                s[rd] = s[rs]
            elif op in (8, 9, 0x18, 0x19):
                s[rt] = s[rs]
            elif op in range(10, 16):
                s[rt] = frozenset((o, True) for o, _ in s[rs])
            s[0] = frozenset()
            return out
    return Tracer


def global_words(prog, start, size):
    """Addresses of the $gp-relative words the function loads or stores."""
    out = set()
    for a in range(start, start + size, 4):
        w = prog.word(a)
        if w >> 21 & 31 == 28 and w >> 26 >= 0x20:
            out.add((prog.gp + ((w & 0xFFFF) ^ 0x8000) - 0x8000) & ~3)
    return sorted(out)


def make(proto, prog, start, size, run, tries=60):
    """-> a case function: Env -> argument list, or RuntimeError.
    run(mem, args, infallible) runs the original under a Tracer."""
    rk, kinds, pointers = proto
    words = global_words(prog, start, size)

    def heal_alloc(e):
        a, e.heal = e.heal, e.heal + OBJECT
        if e.heal > RETURNS:
            raise RuntimeError('healing ran out of space')
        fill(e, a, OBJECT)
        return a

    def fn(e):
        e.heal, e.fixed_top = HEAL, RETURNS
        args = []
        for k, p in zip(kinds, pointers):
            if p:
                a = e.alloc(OBJECT)
                fill(e, a, OBJECT)
                args.append(a)
            else:
                v = word(e.rng)
                args.append(((v & 0xFF) ^ 0x80) - 0x80 & M32 if k == 'B' else v & 0xFF if k == 'b' else v & 0x7FFF if k == 'h' else v)
        for a in words:
            now = int.from_bytes(e.mem[a:a + 4], 'little')
            if a >= BSS:
                e.poke(a, word(e.rng))
            elif BSS <= now < 0x300000:     # initialised to point at an object
                e.poke(a, heal_alloc(e))
        last = ''
        for _ in range(tries):
            try:
                run(e.mem, args, e.infallible)
                return args
            except Heal as h:
                origins, how = h.args
                last = 'cannot place a bad %s address' % how
            put = GENERIC if how == 'jump' else None
            plain = [o for o, shifted in origins if not shifted]
            scaled = [o for o, shifted in origins if shifted]

            def current(o):
                return args[o[1]] if isinstance(o, tuple) else int.from_bytes(e.mem[o:o + 4], 'little')

            def give(o, v):
                if isinstance(o, tuple):
                    args[o[1]] = v
                else:
                    e.poke(o & ~3, v)
            if 'ret' in plain:
                if e.infallible:
                    raise RuntimeError(last)
                e.infallible = True
                continue
            bad = [o for o in plain if o != 'ret' and not HEAL <= current(o) < CODE_END]
            wild = [o for o in scaled if o != 'ret' and current(o) > 3]
            if wild:
                for o in wild:
                    give(o, e.rng.randrange(3))
            elif bad:
                o = min(bad, key=str)
                give(o, put or heal_alloc(e))
            else:
                raise RuntimeError(last)
        raise RuntimeError(last)
    return fn


CODE_END = 0x00380000
