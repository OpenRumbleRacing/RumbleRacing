#!/usr/bin/env python3
"""Behavioural check: does the C in src/ do what the original code does?

    tools/equiv.py [Name ...] [--trials N]

Compiles src/*.c for MIPS with clang (NOT with the real compiler), then runs
the original function out of orig/proto/SLUS_201.74 and the recompiled one in the
same interpreter from identical randomised memory, comparing the return value
and every byte either side changed.

Calls out of src/ (Sony libraries, functions not decompiled yet, actor command
callbacks) hit hooks that give both sides the same scripted answers.  Each call
is logged with its arguments and a checksum of memory at that moment, and the
two logs must agree, so order of calls and of side effects is checked too.

THIS IS NOT A MATCH CHECK.  It says the C is functionally right on the inputs
tried; it says nothing about whether mwccps2 would emit the same bytes.  Only
`make diff` can show that.  `cov` is the share of the original's
reachable instructions the trials executed; any gap is listed, because
unexecuted code is untested code.  (mwcc also leaves unreachable duplicates of
delay-slot instructions behind; control-flow analysis excludes those.)
"""
import argparse
import glob
import math
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ProcessPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from elf32 import Elf32, R_MIPS_26, R_MIPS_HI16, R_MIPS_LO16
from r5900 import Program, BRANCHES
from xmap import Xmap
import autocase

R_MIPS_32 = 2
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS = os.environ.get('EQUIV_MODELS', os.path.join(ROOT, '..', 'rumble-racing-re'))
CLANG = os.environ.get('EQUIV_CLANG', '/opt/homebrew/opt/llvm/bin/clang')
M32 = 0xFFFFFFFF
# 4 MB is enough: the image and the globals used all sit below 0x300000, and
# every trial copies the whole space.
HEAP = 0x00300000
CODE = 0x00380000
STACK = 0x003F0000      # writes in [STACK-64K, STACK+64) are ignored
GLOBALS = 0x001F1800    # checksummed from here up at every hooked call
SCRATCHPAD = 0x00010000 # stands in for 0x70000000, below the image,
DMAREGS = 0x00014000    # and this for 0x1000D000
STOP = 0x003FFF00       # return address that ends a run
MEMSIZE = 0x00400000
CALLBACK = 0x003FF000   # stand-ins for callbacks: an actor's command function,
DESTROY = 0x003FF010    # a resource's destroy(res),
FILEDONE = 0x003FF020   # a file read's done(bytes, error),
LOOKUP = 0x003FF030     # an OL_TexLookup,
ADDSEQ = 0x003FF050     # and a VP_Format's addDataSequence,
OWNPROTO = 0x003FE000   # calls from a unit whose prototype has another order
ABSENT = 0x003FC000     # globals (SLES_*) that only the later build has
STARSEQ = 0x003FF060    # which for the stars takes a shorter list,
STARINIT = 0x003FF070   # and the stars' initDataSequence,
MOONSEQ = 0x003FF080    # and the moon's, which has no texture coordinates,
BOLTSEQ = 0x003FF0A0    # and the lightning's


def sx(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> (bits - 1) else v


def single(w):
    """The EE has no infinities or NaNs: exponent 255 is one more power of two."""
    if w & 0x7F800000 == 0x7F800000:
        return math.ldexp(-(w & 0x7FFFFF | 0x800000) if w >> 31 else w & 0x7FFFFF | 0x800000, 105)
    return struct.unpack('<f', struct.pack('<I', w))[0]


def word(x):
    """The bits of x as a single; overflow saturates, as on the EE."""
    try:
        return struct.unpack('<I', struct.pack('<f', x))[0]
    except OverflowError:
        m = max(0x800000, min(int(math.ldexp(abs(x), -105)), 0xFFFFFF)) if abs(x) < 2.0 ** 129 else 0xFFFFFF
        return 0x7F000000 + m | (x < 0) << 31


def rnd(x):
    return single(word(x))


FMAX = single(0x7FFFFFFF)


class Machine:
    """The integer/move subset of MIPS these functions use.  Anything else
    raises, so an unsupported instruction can never pass silently."""

    def __init__(self, mem):
        self.mem = mem                  # bytearray, address-indexed
        self.r = [0] * 32               # low 32 bits, unsigned
        self.hi64 = [0] * 32            # bits 32..127
        self.f = [0] * 32
        self.lo = self.hi = self.lo1 = self.hi1 = 0
        self.seen = set()
        self.hooks = {}
        self.log = []
        self.ctx = None
        self.eabi = True
        self.cc = False
        self.acc = 0.0                  # the FPU accumulator
        self.vf = [[0.0] * 4 for _ in range(32)]    # VU0, as x, y, z, w
        self.vf[0][3] = 1.0
        self.vacc = [0.0] * 4
        self.q = 0.0

    def cstr(self, a):
        end = self.mem.find(0, a)
        if end < 0:
            raise RuntimeError('unterminated string at 0x%08X' % a)
        return bytes(self.mem[a:end])

    def call_hook(self, pc):
        name, spec, effect = self.hooks[pc]
        raw, ni, nf = [], 0, 0
        for k, t in enumerate(spec):
            if self.eabi:           # singles and the rest are counted apart
                raw.append(self.f[12 + nf] if t == 'd' and nf < 8 else
                           self.r[4 + ni] if t != 'd' and ni < 8 else   # the ninth on, by stack
                           self.load(self.r[29] + 8 * (max(ni - 8, 0) + max(nf - 8, 0)), 4))
                nf, ni = nf + (t == 'd'), ni + (t != 'd')
            elif t == 'd' and k < 2 and spec[:k].strip('d') == '':
                raw.append(self.f[12 + 2 * k])
            else:                   # o32 passes the fifth argument on by stack
                raw.append(self.r[4 + k] if k < 4 else
                           self.load(self.r[29] + 16 + 4 * (k - 4), 4))
        # Integers first: where the singles stood among them is not in the original.
        self.log.append((name, [self.describe(k, v) for k, v in
                                sorted(zip(spec, raw), key=lambda kv: kv[0] == 'd')],
                         zlib.crc32(memoryview(self.mem)[GLOBALS:CODE])))
        ret = effect(self.ctx, self, *raw)
        for k in (1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25):
            self.r[k], self.hi64[k] = 0xBAD00000 + k, M32   # gone after a call
        self.lo = self.hi = self.lo1 = self.hi1 = 0xBAD0BAD0
        for k in range(1, 20):
            self.f[k] = 0xBAD00000 + k
        self.f[0] = self.r[2] = (ret or 0) & M32
        self.hi64[2] = M32 if self.r[2] >> 31 else 0
        if not self.eabi:           # the high word of a 64-bit result
            self.r[3] = self.hi64[2]

    def describe(self, kind, v):
        """Argument as compared: stack and code addresses differ by side."""
        if kind == 's':
            return self.cstr(v)
        if kind in 'bB':
            return v & 0xFF
        if kind == 'h':
            return v & 0xFFFF
        if kind == 'f':
            return self.ctx.funcname(v)
        if STACK - 0x10000 <= v < STACK + 64:
            return 'stack'
        return v

    @staticmethod
    def mapped(a):
        """Where in `mem` an address outside main memory is kept."""
        if a >> 28 == 2:                # the uncached mirror
            return a & 0x0FFFFFFF
        if a >> 14 == 0x70000000 >> 14:                 # the scratchpad
            return SCRATCHPAD + (a & 0x3FFF)
        if 0x1000D000 <= a < 0x1000F000:                # DMA channels 8 and 9, control
            return DMAREGS + (a - 0x1000D000)
        return a

    def load(self, a, n):
        a = self.mapped(a)
        if a % n or not 0x1000 <= a <= len(self.mem) - n:
            raise RuntimeError('bad load%d at 0x%08X' % (n * 8, a))
        return int.from_bytes(self.mem[a:a + n], 'little')

    def store(self, a, v, n):
        a = self.mapped(a)
        if a % n or not 0x1000 <= a <= len(self.mem) - n:
            raise RuntimeError('bad store%d at 0x%08X' % (n * 8, a))
        self.mem[a:a + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, 'little')

    def run(self, pc, limit=200000):
        npc = pc + 4
        r = self.r
        for _ in range(limit):
            if pc == STOP:
                return
            if pc in self.hooks:
                self.call_hook(pc)
                pc, npc = r[31], r[31] + 4
                continue
            self.seen.add(pc)
            w = self.load(pc, 4)
            pc, npc = self.step(w, pc, npc)
            r[0] = self.hi64[0] = 0
        raise RuntimeError('ran past the instruction limit')

    def vu0(self, w, pc):
        """The COP2 words the twister code uses, each step rounded to a single."""
        rs, ft, fs, fd, fn = w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 0x3F
        vf, on = self.vf, [w >> 24 - k & 1 for k in range(4)]
        a, b = vf[fs], vf[ft]
        if rs == 5:                     # qmtc2
            q = self.r[ft] | self.hi64[ft] << 32
            vf[fs] = [single(q >> 32 * k & M32) for k in range(4)]
            return
        op = fd << 2 | fn & 3 if fn >= 0x3C else None
        if not rs & 16 or op in (0x2F, 0x3B):                   # vnop, vwaitq
            if rs & 16:
                return
            raise RuntimeError('COP2 rs %d at 0x%08X' % (rs, pc))
        if fn == 0x38:
            return self.microprogram((w >> 6 & 0x7FFF) * 8, pc)
        if op == 0x30:                                          # vmove
            if ft:
                b[:] = [n if k else t for n, k, t in zip(a, on, b)]
            return
        if op == 0x3A:                                          # vrsqrt
            x, y = a[w >> 21 & 3], rnd(math.sqrt(abs(b[w >> 23 & 3])))
            self.q = rnd(x / y) if y else FMAX
            return
        cross = [a[1] * b[2], a[2] * b[0], a[0] * b[1], 0.0]    # vopmula, vopmsub
        bc = [b[fn & 3]] * 4
        acc = self.vacc
        add = lambda x, y: [rnd(i + rnd(j)) for i, j in zip(x, y)]
        mul = lambda x, y: [rnd(i * j) for i, j in zip(x, y)]
        neg = lambda x: [-i for i in x]
        out = {0: lambda: add(a, bc), 1: lambda: add(a, neg(bc)), 2: lambda: add(acc, mul(a, bc)),
               6: lambda: mul(a, bc)}.get(fn >> 2) if fn < 0x1C else \
            {0x1C: lambda: mul(a, [self.q] * 4), 0x28: lambda: add(a, b), 0x2A: lambda: mul(a, b),
             0x2B: lambda: [max(i, j) for i, j in zip(a, b)], 0x2F: lambda: [min(i, j) for i, j in zip(a, b)],
             0x2C: lambda: add(a, neg(b)), 0x2E: lambda: add(acc, neg(cross))}.get(fn) if op is None else \
            {0: lambda: add(a, bc), 2: lambda: add(acc, mul(a, bc)), 6: lambda: mul(a, bc)}.get(op >> 2) \
            if op < 0x1C else {0x2E: lambda: [rnd(x) for x in cross]}.get(op)
        if not out:
            raise RuntimeError('COP2 0x%08X at 0x%08X' % (w, pc))
        new, to = out(), acc if op is not None else vf[fd]
        if op is not None or fd:        # vf0 is constant
            to[:] = [n if k else t for n, k, t in zip(new, on, to)]

    def microprogram(self, at, pc):
        """What the VU0 microprograms compute, transcribed from the code that
        LLVU0_vUploadMicroCode sends (0x001DA010 in the image)."""
        vf = self.vf

        def mix(v, m):              # v[0] * m[0] + v[1] * m[1] + ...
            acc = [rnd(x * v[0]) for x in m[0]]
            for c, row in zip(v[1:], m[1:]):
                acc = [rnd(t + rnd(x * c)) for t, x in zip(acc, row)]
            return acc
        if at in (0, 0x80):         # 1-4 times 5-8 into 9-12, or 13-16 into 17-20
            m, to = (5, 9) if at == 0 else (13, 17)
            vf[to:to + 4] = [mix(vf[1 + k], vf[m:m + 4]) for k in range(4)]
            return
        if at == 0x160:             # vf9 along the axes in 1-3; w is left alone
            v = vf[9]
            vf[10][:3] = [rnd(rnd(rnd(row[0] * v[0]) + rnd(row[1] * v[1])) + rnd(row[2] * v[2])) for row in vf[1:4]]
            return
        if at not in (0x318, 0x358):
            raise RuntimeError('microprogram 0x%X at 0x%08X' % (at, pc))
        if at == 0x358:             # scale the rows by vf19 squared first
            vf[19][:3] = [rnd(x * x) for x in vf[19][:3]]
            for k in range(3):
                vf[15 + k] = [rnd(x * vf[19][k]) for x in vf[15 + k]]
        a = vf[15:18]               # inverse of a rotation and a translation
        vf[9][:3] = [-x for x in vf[18][:3]]
        for k in range(3):
            vf[1 + k] = [a[0][k], a[1][k], a[2][k], a[k][3]]
        vf[4] = mix(vf[9][:3], vf[1:4])[:3] + [1.0]

    def fpu(self, fn, a, b, old, pc):
        """Singles.  Host rounding, not the EE's: fine for comparing two
        versions of the same arithmetic, wrong as an absolute result."""
        if fn == 6: return a
        if fn == 5: return a & 0x7FFFFFFF
        if fn == 7: return a ^ 0x80000000
        x, y = single(a), single(b)
        if fn >= 0x30:
            self.cc = bool(fn & 4 and x < y or fn & 2 and x == y)
            return old
        if fn in (0x0D, 0x24):          # trunc.w.s, and cvt.w.s: the EE truncates too
            return max(-1 << 31, min((1 << 31) - 1, int(x) if abs(x) < 1e30 else
                                     (1 << 31) * (1 if x > 0 else -1))) & M32
        if fn == 3 and y == 0:
            return 0x7FFFFFFF | (a ^ b) & 0x80000000
        if fn == 4:                     # sqrt.s
            return word(math.sqrt(abs(x)))
        if fn in (0x18, 0x19, 0x1A):    # adda.s, suba.s, mula.s
            self.acc = rnd(x + y if fn == 0x18 else x - y if fn == 0x19 else x * y)
            return old
        if fn in (0x1C, 0x1D):          # madd.s, msub.s
            return word(self.acc + (-1 if fn & 1 else 1) * rnd(x * y))
        if fn > 3:
            raise RuntimeError('fpu funct 0x%02X at 0x%08X' % (fn, pc))
        return word(x + y if fn == 0 else x - y if fn == 1 else x * y if fn == 2 else x / y)

    def divide(self, a, b, signed, pipe=''):
        if signed:
            a, b = sx(a, 32), sx(b, 32)
        if b:
            q = abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)
            rem = a - q * b
        else:                           # what the EE leaves
            q, rem = 1 if a < 0 else -1, a
        setattr(self, 'lo' + pipe, q & M32); setattr(self, 'hi' + pipe, rem & M32)

    def step(self, w, pc, npc):
        r = self.r
        op, rs, rt, rd = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        sa, fn, ui = (w >> 6) & 31, w & 63, w & 0xFFFF
        si = sx(ui, 16)
        nxt = npc + 4

        up = self.hi64

        def wr(d, v):           # 32-bit result, sign-extended to 64
            r[d] = v & M32
            up[d] = up[d] >> 32 << 32 | (M32 if v & 0x80000000 else 0)

        def rd64(n):
            return r[n] | (up[n] & M32) << 32

        def wr64(d, v):
            r[d] = v & M32
            up[d] = up[d] >> 32 << 32 | (v >> 32) & M32

        def branch(taken, likely):
            if taken:
                return npc, pc + 4 + si * 4
            return (npc + 4, npc + 8) if likely else (npc, nxt)

        a, b = r[rs], r[rt]
        if op == 0:
            if   fn == 0x00: wr(rd, b << sa)
            elif fn == 0x02: wr(rd, b >> sa)
            elif fn == 0x03: wr(rd, sx(b, 32) >> sa)
            elif fn == 0x04: wr(rd, b << (a & 31))
            elif fn == 0x06: wr(rd, b >> (a & 31))
            elif fn == 0x07: wr(rd, sx(b, 32) >> (a & 31))
            elif fn == 0x08: return npc, a
            elif fn == 0x09: wr(rd, pc + 8); return npc, a
            elif fn == 0x0A:
                if rd64(rt) == 0: wr64(rd, rd64(rs))    # movz
            elif fn == 0x0B:
                if rd64(rt) != 0: wr64(rd, rd64(rs))    # movn
            elif fn == 0x10: wr(rd, self.hi)
            elif fn == 0x12: wr(rd, self.lo)
            elif fn in (0x18, 0x19):
                p = sx(a, 32) * sx(b, 32) if fn == 0x18 else a * b
                self.lo, self.hi = p & M32, (p >> 32) & M32
                wr(rd, p)               # R5900 3-operand form; rd=0 otherwise
            elif fn in (0x1A, 0x1B): self.divide(a, b, fn == 0x1A)
            elif fn == 0x34:                # teq, clang's guard before a division
                if a == b: raise RuntimeError('trap at 0x%08X' % pc)
            elif fn in (0x20, 0x21): wr(rd, a + b)
            elif fn in (0x22, 0x23): wr(rd, a - b)
            elif fn == 0x24: wr64(rd, rd64(rs) & rd64(rt))
            elif fn == 0x25: wr64(rd, rd64(rs) | rd64(rt))
            elif fn == 0x26: wr64(rd, rd64(rs) ^ rd64(rt))
            elif fn == 0x27: wr64(rd, ~(rd64(rs) | rd64(rt)))
            elif fn == 0x2D: wr64(rd, rd64(rs) + rd64(rt))
            elif fn == 0x2F: wr64(rd, rd64(rs) - rd64(rt))
            elif fn in (0x38, 0x3C): wr64(rd, rd64(rt) << (sa + (fn & 4) * 8))
            elif fn in (0x3A, 0x3E): wr64(rd, rd64(rt) >> (sa + (fn & 4) * 8))
            elif fn in (0x3B, 0x3F): wr64(rd, sx(rd64(rt), 64) >> (sa + (fn & 4) * 8))
            elif fn == 0x2A: wr(rd, sx(a, 32) < sx(b, 32))
            elif fn == 0x2B: wr(rd, a < b)
            else: raise RuntimeError('SPECIAL funct 0x%02X at 0x%08X' % (fn, pc))
        elif op == 1 and rt in (0, 1, 2, 3):
            return branch((sx(a, 32) >= 0) == bool(rt & 1), rt & 2)
        elif op in (2, 3):
            if op == 3:
                wr(31, pc + 8)
            return npc, ((pc + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
        elif op in (4, 5, 0x14, 0x15):
            return branch((a == b) != bool(op & 1), op & 0x10)
        elif op in (6, 7, 0x16, 0x17):
            return branch((sx(a, 32) <= 0) != bool(op & 1), op & 0x10)
        elif op in (8, 9): wr(rt, a + si)
        elif op in (0x18, 0x19): wr64(rt, rd64(rs) + si)
        elif op == 0x0A: wr(rt, sx(a, 32) < si)
        elif op == 0x0B: wr(rt, a < (si & M32))
        elif op == 0x0C: wr64(rt, rd64(rs) & ui)
        elif op == 0x0D: wr64(rt, rd64(rs) | ui)
        elif op == 0x0E: wr64(rt, rd64(rs) ^ ui)
        elif op == 0x0F: wr(rt, ui << 16)
        elif op == 0x11 and rs == 0: wr(rt, self.f[rd])
        elif op == 0x11 and rs == 4: self.f[rd] = b
        elif op == 0x11 and rs == 8:        # bc1f / bc1t / bc1fl / bc1tl
            return branch(self.cc == bool(rt & 1), rt & 2)
        elif op == 0x11 and rs == 20 and fn == 0x20:        # cvt.s.w
            self.f[sa] = struct.unpack('<I', struct.pack('<f', sx(self.f[rd], 32)))[0]
        elif op == 0x11 and rs == 16:
            # The EE's sqrt.s takes ft, clang's takes fs; the other field is 0.
            fs = rt if fn == 4 and not rd else rd
            self.f[sa] = self.fpu(fn, self.f[fs], self.f[rt], self.f[sa], pc)
        elif op == 0x1C and fn in (0x1A, 0x1B): self.divide(a, b, fn == 0x1A, '1')
        elif op == 0x1C and fn == 0x04:                         # plzcw
            wr(rd, sum((31 - ((x ^ -(x >> 31)) & 0xFFFFFFFF).bit_length() & 0xFFFFFFFF) << s for x, s in ((a & 0xFFFFFFFF, 0), (a >> 32 & 0xFFFFFFFF, 32))))
        elif op == 0x1C and fn == 0x10: wr(rd, self.hi1)
        elif op == 0x1C and fn == 0x12: wr(rd, self.lo1)
        elif op == 0x1C and fn == 0x29 and sa == 0x1B:      # pcpyh
            r[rd], up[rd] = (b & 0xFFFF) * 0x10001, \
                (b & 0xFFFF) * 0x10001 | ((up[rt] >> 32 & 0xFFFF) * 0x100010001 * 0x10000 +
                                          (up[rt] >> 32 & 0xFFFF)) << 32
        elif op == 0x1C and fn in (0x18, 0x19):
            wr(rd, a * b)               # mult1/multu1: low word is sign-blind
        elif op == 0x1C and fn == 0x28 and sa == 0x18 and rt == 0:
            r[rd], up[rd] = a, up[rs]   # move-quad idiom
        elif op == 0x1C and (fn, sa) == (0x09, 0x0E):           # pcpyld
            r[rd], up[rd] = b, up[rt] & M32 | rd64(rs) << 32
        elif op == 0x1C and (fn, sa) == (0x08, 0x12):           # pextlw
            r[rd], up[rd] = b, a | (up[rt] & M32) << 32 | (up[rs] & M32) << 64
        elif op == 0x1C and (fn, sa) == (0x09, 0x12):           # pand
            r[rd], up[rd] = a & b, up[rs] & up[rt]
        elif op == 0x12:
            self.vu0(w, pc)
        else:
            ea = (a + si) & M32
            if   op == 0x20: wr(rt, sx(self.load(ea, 1), 8))
            elif op == 0x21: wr(rt, sx(self.load(ea, 2), 16))
            elif op == 0x23: wr(rt, self.load(ea, 4))
            elif op == 0x24: wr(rt, self.load(ea, 1))
            elif op == 0x25: wr(rt, self.load(ea, 2))
            elif op == 0x28: self.store(ea, b, 1)
            elif op == 0x29: self.store(ea, b, 2)
            elif op == 0x2B: self.store(ea, b, 4)
            elif op in (0x22, 0x26):            # lwl, lwr
                k, v = 8 * (ea & 3), self.load(ea & ~3, 4)
                wr(rt, v << 24 - k | b & (1 << 24 - k) - 1 if op == 0x22 else
                   v >> k | b & ~(M32 >> k))
            elif op in (0x2A, 0x2E):            # swl, swr
                k, v = 8 * (ea & 3), self.load(ea & ~3, 4)
                self.store(ea & ~3, v & ~(M32 >> 24 - k) | b >> 24 - k if op == 0x2A else
                           v & (1 << k) - 1 | b << k & M32, 4)
            elif op == 0x31: self.f[rt] = self.load(ea, 4)
            elif op == 0x39: self.store(ea, self.f[rt], 4)
            elif op == 0x1E:
                q = self.load(ea & ~15, 16)
                r[rt], up[rt] = q & M32, q >> 32
            elif op == 0x36:
                q = self.load(ea & ~15, 16)
                self.vf[rt] = [single(q >> 32 * k & M32) for k in range(4)]
            elif op == 0x3E:
                self.store(ea & ~15, sum(word(x) << 32 * k for k, x in enumerate(self.vf[rt])), 16)
            elif op == 0x35:                    # ldc1, sdc1: clang saves $f20.. in pairs
                self.f[rt], self.f[rt + 1] = self.load(ea, 4), self.load(ea + 4, 4)
            elif op == 0x3D:
                self.store(ea, self.f[rt] | self.f[rt + 1] << 32, 8)
            elif op == 0x37: wr64(rt, self.load(ea, 8))
            elif op == 0x3F: self.store(ea, rd64(rt), 8)
            elif op == 0x1F: self.store(ea & ~15, b | self.hi64[rt] << 32, 16)
            else: raise RuntimeError('opcode 0x%02X at 0x%08X' % (op, pc))
        return npc, nxt


# ---- building and loading the C ------------------------------------------

def build_units(tmp, srcs, xmap, externs, addrs, protos):
    """Compile, place and link the units -> {func: address}, [(addr, bytes)]

    A call to something that is neither in src/ nor in EXTERNS is added to
    AUTO at its address in the link map, with hooks from its prototype."""
    absent = {}         # SLES_*: what this build does not have gets a stand-in address
    funcs, placed, base = {}, [], CODE
    helper = os.path.join(tmp, 'equiv_memcpy.c')    # clang calls these to copy structs
    with open(helper, 'w') as f:
        f.write('void *memcpy(void *d, const void *s, unsigned n)\n'
                '{ char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }\n'
                'void *memmove(void *d, const void *s, unsigned n)\n'
                '{ char *a = d; const char *b = s;\n'
                '  if (a <= b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n];\n'
                '  return d; }\n')
    for src in list(srcs) + [helper]:
        obj = os.path.join(tmp, os.path.basename(src)[:-2] + '.o')
        # -Dstatic= : statics nothing in the unit writes would be folded to 0.
        # -Dinline= : without static, an inline clang leaves out of line would be undefined.
        subprocess.run([CLANG, '-target', 'mipsel-none-elf', '-mips2', '-mno-check-zero-division', '-mabi=32',
                        '-O1', '-G0', '-fno-pic', '-mno-abicalls', '-ffreestanding',
                        '-fno-builtin', '-fno-strict-aliasing', '-fno-jump-tables',
                        '-Dstatic=', '-Dinline=inline __attribute__((always_inline))', '-Wno-everything', '-I', os.path.join(ROOT, 'include'),
                        '-c', '-o', obj, src], check=True)
        elf = Elf32(obj)
        syms, at = elf.symbols(), {}
        for k, sec in enumerate(elf.sections):
            if sec.type == 1 and sec.flags & 2 and sec.size:
                at[k] = base
                base += (sec.size + 0xFF) & ~0xFF
        for s in syms:
            if s.info & 15 == 2 and s.shndx in at:
                funcs[s.name] = at[s.shndx] + s.value
        placed.append((src, elf, syms, at))
    if base > CALLBACK - 0x20000:
        sys.exit('compiled code overlaps the test stack')

    blobs = []
    for src, elf, syms, at in placed:
        own = autocase.declared([src])
        where = xmap.data_addresses(os.path.basename(src))

        def value(s, kind=None):
            if kind in (R_MIPS_HI16, R_MIPS_LO16) and s.name in funcs and s.name in addrs:
                return addrs[s.name]    # a stored function pointer: same on both sides
            if s.name in where:         # game globals live at their real address
                return where[s.name]
            if s.shndx in at:
                return at[s.shndx] + s.value
            if s.name in funcs:
                return funcs[s.name]
            if s.name in externs:
                return externs[s.name]
            if s.name.startswith('SLES_'):
                return absent.setdefault(s.name, ABSENT + 0x100 * len(absent))
            a = addrs.get(s.name)
            if a:
                rk, kinds, _p = protos.get(s.name, (None, '', []))
                AUTO[s.name] = (a, kinds, rk)
                mine = own.get(s.name, (rk, kinds))[1]
                if kind == R_MIPS_26 and mine != kinds and sorted(mine) == sorted(kinds):
                    # o32 passes the arguments elsewhere when their order differs
                    a = OWN.setdefault((s.name, mine), OWNPROTO + 16 * len(OWN))
                    AUTO['%s(%s)' % (s.name, mine)] = (a, mine, rk)
                return a
            sys.exit('%s: no address for %r (link map or EXTERNS)'
                     % (os.path.basename(src), s.name or 'section %d' % s.shndx))

        for k, addr in at.items():
            sec = elf.sections[k]
            text, his, los = bytearray(elf.section_data(sec)), [], {}
            for off, rel in sorted(elf.relocs(sec.name).items()):
                val = value(syms[rel.sym], rel.type)
                w = struct.unpack_from('<I', text, off)[0]
                if rel.type == R_MIPS_26:
                    w = w & 0xFC000000 | ((val + ((w & 0x3FFFFFF) << 2)) >> 2) & 0x3FFFFFF
                elif rel.type == R_MIPS_HI16:
                    his.append((off, rel.sym, val))
                    continue
                elif rel.type == R_MIPS_LO16:
                    lo = los[rel.sym] = sx(w, 16)
                    for ho, hs, hv in his:
                        if hs == rel.sym:
                            hw = struct.unpack_from('<I', text, ho)[0]
                            full = hv + ((hw & 0xFFFF) << 16) + lo
                            struct.pack_into('<I', text, ho, hw & 0xFFFF0000 |
                                             ((full + 0x8000) >> 16) & 0xFFFF)
                    his = [h for h in his if h[1] != rel.sym]
                    w = w & 0xFFFF0000 | (val + lo) & 0xFFFF
                elif rel.type == R_MIPS_32:
                    w = (w + val) & M32
                else:
                    sys.exit('%s: unhandled relocation type %d' % (src, rel.type))
                struct.pack_into('<I', text, off, w)
            for ho, hs, hv in his:      # its LO16s are all earlier: a block moved down
                if hs not in los:
                    sys.exit('%s: HI16 without LO16' % src)
                hw = struct.unpack_from('<I', text, ho)[0]
                full = hv + ((hw & 0xFFFF) << 16) + los[hs]
                struct.pack_into('<I', text, ho, hw & 0xFFFF0000 | ((full + 0x8000) >> 16) & 0xFFFF)
            blobs.append((addr, bytes(text)))
    return funcs, blobs


# ---- calls out of src/ -----------------------------------------------------

class Ctx:
    """Scripted outside world.  Both sides get their own copy, same seed."""

    def __init__(self, seed, top, names):
        self.rng, self.top, self.names = random.Random(seed), top, names
        self.sizes = (0x100, 0x18F, 0x190, 0x20F, 0x210, 0x300)
        self.infallible = False

    def funcname(self, a):
        return self.names.get(a, a)

    def alloc(self, n):
        a = self.top = (self.top + 63) & ~63
        self.top += n
        if self.top > CODE:
            raise RuntimeError('out of test heap')
        return a


def pick(*vals):
    return lambda ctx, m, *a: ctx.rng.choice(vals)


def _alloc(ctx, m, size, *rest):
    if ctx.infallible:              # caller does not check for NULL
        return ctx.alloc(size)
    size = size if size < 0x10000 else 16       # absurd sizes: contents unused
    return ctx.alloc(size) if ctx.rng.random() < .8 else 0


def _sprintf(ctx, m, dst, fmt, arg):
    out, *rest = m.cstr(fmt).split(b'%s')
    for k, part in enumerate(rest):         # up to two, both in registers
        out += m.cstr(m.r[6 + k]) + part
    m.mem[dst:dst + len(out) + 1] = out + b'\0'
    return len(out)


def _search(ctx, m, out, name):
    if ctx.rng.random() < .75:
        return 0
    m.mem[out:out + 32] = struct.pack('<II', ctx.rng.getrandbits(20),
                                      ctx.rng.choice((ctx.rng.randrange(0x4000), 0x90000001))) + ctx.rng.randbytes(24)
    return 1


def _padread(ctx, m, port, slot, data):
    m.mem[data:data + 8] = bytes(ctx.rng.choice(c) for c in (
        (0, 0, 0, 1), (0, 0x41, 0x73), range(256), range(256), range(256), range(256),
        (0, 0x55, 0x56, 0xAA, 0xAB, 0xFF), (0, 0x55, 0x56, 0xAA, 0xAB, 0xFF)))
    return ctx.rng.choice((0, 1, 1, 1))


def _actorcmd(ctx, m, cmd, actor, a1, a2):
    if cmd == 1:
        return ctx.rng.choice(ctx.sizes)
    if cmd == 2:        # ActorInit, which may be on the caller's stack
        m.log.append(('init', bytes(m.mem[a1:a1 + 16])))
    if cmd == 10:       # ActorLifeMsg; byte 7 is padding
        m.log.append(('life', bytes(m.mem[a1:a1 + 7]), bytes(m.mem[a1 + 8:a1 + 12])))
    return ctx.rng.getrandbits(32)


def _addseq(ctx, m, seq):
    """Log the vertices handed over: they are on the caller's stack."""
    count, at, uv, rgba = (m.load(seq + o, 4) for o in (0, 0x1C, 0x20, 0x24))
    m.log.append(('sequence', count, bytes(m.mem[at:at + 16 * count]),
                  bytes(m.mem[uv:uv + 8 * count]), bytes(m.mem[rgba:rgba + 4 * count])))


def _moonseq(ctx, m, seq):
    """As _addseq, for VP_ColorSequence."""
    count, at, rgba = (m.load(seq + o, 4) for o in (0, 0x14, 0x18))
    m.log.append(('sequence', count, bytes(m.mem[at:at + 16 * count]), bytes(m.mem[rgba:rgba + 4 * count])))


def _boltseq(ctx, m, seq):
    """As _addseq, for CylinderSequence."""
    count, kind, at, rgba = (m.load(seq + o, 4) for o in (0, 4, 8, 12))
    m.log.append(('sequence', count, kind, bytes(m.mem[at:at + 16 * count]), bytes(m.mem[rgba:rgba + 16])))


def _starseq(ctx, m, seq):
    """As _addseq, for ST_StarList.  Leaves a packet, as the real one does."""
    count, at = m.load(seq, 4), m.load(seq + 4, 4)
    m.log.append(('stars', count, bytes(m.mem[at:at + 0x80 * count])))
    mgr = m.load(0x1F53E0, 4)               # VP_spCurrentVUPacketMgr_g
    m.store(mgr + 0x20, m.load(mgr + 0x20, 4) + 16 * ctx.rng.randrange(1, 9), 4)


def _starinit(ctx, m, seq):
    """Clears the dead stack below the caller: see _stars."""
    m.mem[m.r[29] - 0x400:m.r[29]] = bytes(0x400)
    return 0


def _texlookup(ctx, m, element, group, texture, context, tex0, miptbp1, clamp):
    if ctx.rng.random() < .5:
        return 0
    m.store(context, ctx.rng.randrange(3), 4)
    for a in (tex0, miptbp1, clamp):
        m.store(a, ctx.rng.getrandbits(64), 8)
    return 1


def _strcpy(ctx, m, dst, src):
    s = m.cstr(src) + b'\0'
    m.mem[dst:dst + len(s)] = s
    return dst


# name: (address or None when recovered, argument kinds, effect)
_v = pick(0)
EXTERNS = {
    'strlen': ('s', lambda ctx, m, s: len(m.cstr(s))),
    'strcpy': ('is', _strcpy),
    'sprintf': ('iss', _sprintf),
    'tanf': ('d', autocase.result('d')),
    'fmodf': ('dd', autocase.result('d')),
    'Mem_AllocFunc': ('ii', _alloc),
    'Circular_MemAllocFunc': ('iii', _alloc),
    'Circular_MemFreeFunc': ('i', _v),
    'CreateMemPoolFunc': ('iii', _alloc),
    'DeleteMemPool': ('i', _v),
    'GetThreadId': ('', pick(1, 7)),
    'ChangeThreadPriority': ('ii', _v),
    'sceCdInit': ('i', pick(0, 1, 1, 1)),
    'sceCdSearchFile': ('is', _search),
    'sceCdRead': ('iiii', pick(0, 0, 0, 1)),
    'sceCdGetError': ('', pick(0, 0, 0x13, -1)),
    'sceCdCallback': ('f', _v),
    'scePadInit': ('i', pick(0, 1, 1, 1)),
    'scePadPortOpen': ('iii', pick(0, 1, 1, 1, 1, 1)),
    'scePadGetState': ('ii', pick(0, 1, 2, 6, 6, 6)),
    'scePadGetReqState': ('ii', pick(0, 0, 1, 2)),
    'scePadRead': ('iii', _padread),
    'scePadInfoMode': ('iiii', pick(0, 1, 4, 4, 4, 7, 7, -1)),
    'scePadInfoAct': ('iiii', pick(0, 1, 0, 1, 2, 3)),
    'scePadSetMainMode': ('iiii', pick(0, 1)),
    'scePadSetActAlign': ('iii', pick(0, 1)),
    'scePadInfoPressMode': ('ii', pick(0, 1, 2)),
    'ActBase_WhichCmd': ('i', pick(CALLBACK)),
    'SupAct_DelActorFromSupActor': ('i', _v),
    'CtrlFct_SendMail': ('iii', _v),
    'ParticleFountain_SendMail': ('iii', _v),
    'ActFixe_SimpleGroundSendMail': ('iii', _v),
    'CameraZone_DownloadInstance': ('i', _v),
    'ParticleInfo_DownloadInstance': ('i', _v),
    'ParticleFountain_DownloadInstance': ('i', _v),
    'StartLine_DownloadInstance': ('i', _v),
    'ActStat_DownloadInstance': ('i', _v),
    'Variables_Parse': ('iiii', pick(0, 1, 1, 1)),
    'UAudio_DelTravelSound': ('i', _v),
    'PN_vEnableTextureLookupCallback': ('i', _v),
    'AR_vSetArrowObject3D': ('i', _v),
    'SS_vReleaseSimpleShadowBuffer': ('i', _v),
    'FE_AcceptCarObject': ('', pick(0, 3, -1)),
}
for _n, _k in (('sceCdMmode', 'i'), ('sceCdDiskReady', 'i'), ('sceCdGetDiskType', ''),
               ('sceCdSync', 'i'), ('sceCdInitEeCB', 'iii'), ('sceFsReset', ''),
               ('scePadEnd', ''), ('scePadPortClose', 'ii'), ('scePadSetActDirect', 'iii')):
    EXTERNS[_n] = (_k, _v)

AUTO = {}       # name: (address, argument kinds, return kind), by build_units
OWN = {}        # (name, argument kinds): stand-in address, likewise

# Bodies the size analysis cannot measure (tail calls); from the map's size.
SIZES = {'Misc_InitModule': 8, 'Resources_UpdateOldResourceTime': 0x48}


# ---- one randomised initial state per trial -------------------------------

class Env:
    def __init__(self, base_mem, rng, where):
        self.mem, self.rng, self.where = bytearray(base_mem), rng, where
        self.top = HEAP
        self.sizes = None           # see _actorcmd
        self.infallible = False     # see _alloc
        self.files = _files_o3d
        self.fixed_top = None       # where hooks allocate, if not after our heap

    def alloc(self, n):
        a = self.top
        self.top += (n + 31) & ~15
        if self.top > CODE:
            raise RuntimeError('out of test heap')
        self.mem[a:a + n] = self.rng.randbytes(n)
        return a

    def poke(self, a, v, n=4):
        self.mem[a:a + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, 'little')

    def scramble(self, name, n):
        a = self.where[name]
        self.mem[a:a + n] = self.rng.randbytes(n)
        return a

    def ptr(self, name, size):
        """Point a global at a fresh random object."""
        a = self.alloc(size)
        self.poke(self.where[name], a)
        return a

    def w(self):
        return self.rng.choice((0, 1, M32, 0x80000000, self.rng.getrandbits(32),
                                self.rng.getrandbits(8)))


CASES = {}


def case(name, sig='', ret=True, more=1):
    """sig: one char per argument, i or f.  ret=False for void.  more: multiply
    the trial count, for functions with many paths."""
    def deco(fn):
        CASES[name] = (fn, sig, ret, more)
        return fn
    return deco


for _n in ('Circular_CloseModule', 'MF_vInitModule', 'MF_vCloseModule',
           'VI_vCloseModule', 'Misc_CloseModule'):
    case(_n, ret=False)(lambda e: [])


def _simple(name, glob, size, sig, ret=False, limit=None):
    @case(name, sig, ret)
    def fn(e):
        e.ptr(glob, size)
        return [e.rng.randrange(limit) if limit and k == 0 else e.w()
                for k in range(len(sig))]


for _n, _s, _r in (('FO_vSetCurrentAddMode', 'i', False),
                   ('FO_vSetCurrentViewport', 'iiii', False),
                   ('FO_vSetCurrentSpacingScaleFactor', 'f', False),
                   ('FO_vSetCurrentScaleFactor', 'ff', False),
                   ('FO_vSetCurrentTextMode', 'i', False)):
    _simple(_n, 'FO_sgspCurrentFontMgr', 0x208, _s, _r)


def _fontmgr(e, mode, lists=2):
    """A font manager with `lists` fonts and queues.  The enums hold real values:
    the original sign-extends some of them and zero-extends others."""
    mgr = e.ptr('FO_sgspCurrentFontMgr', 0x208)
    cur = mgr + 0x3C
    queues = e.alloc(lists * 0x1C404)
    e.poke(mgr + 0x34, queues)
    for i in range(10):
        e.poke(mgr + 0xC + 4 * i, 0)
    for i in range(lists):
        font = e.alloc(0x18B00)
        e.poke(mgr + 0xC + 4 * i, font)
        e.poke(font + 0x18AF4, e.rng.randrange(2), 1)
        e.poke(queues + i * 0x1C404 + 0x1C400, e.rng.randrange(5))
    for o, n in ((0x0C, 2), (0xA0, 19), (0xA1, 2), (0xA2, 2), (0xB4, 19)):
        e.poke(cur + o, e.rng.randrange(n), 1)
    for o in (0x00, 0x04, 0xA8):
        e.poke(cur + o, word(e.rng.choice((0.0, 1.0, e.rng.uniform(-9, 9)))))
    e.poke(cur + 0x9C, e.rng.randrange(lists))
    e.poke(mgr + 0x200, mode, 1)
    return mgr


@case('FO_eGetCurrentAddMode')
def _(e):
    _fontmgr(e, e.rng.randrange(2), 1)
    return []


@case('FO_vAddStringToDisplayList', 'iff', False, 2)
def _(e):
    _fontmgr(e, e.rng.choice((0, 0, 1, 1, 2)))
    s = e.alloc(0x40)
    n = e.rng.randrange(0x40)
    e.mem[s:s + n] = bytes(e.rng.randrange(1, 256) for _ in range(n))
    e.poke(s + n, 0, 1)
    return [s, word(e.rng.uniform(0, 1)), word(e.rng.uniform(0, 1))]


@case('FO_vSetWidthEnvelopeSectionEntry', 'ifi', False)
def _(e):
    _fontmgr(e, 0, 1)
    color = e.alloc(16)
    for i in range(4):
        e.poke(color + 4 * i, word(e.rng.choice((0.0, 1.0, e.rng.random()))))
    return [e.rng.randrange(4), word(e.rng.random()), color]


_simple('VM_vSetNumberOfUsedViewports', 'VM_gspCurrentViewportMgr', 0x234C, 'i')
_simple('VM_vSetCurrentViewport', 'VM_gspCurrentViewportMgr', 0x234C, 'i', limit=2)
_simple('HU_vSetViewportViewConfig', 'HU_gspCurrentHUDMgr_s', 0x2080, 'ii', limit=2)
_simple('HU_vSetViewportCurrentLap', 'HU_gspCurrentHUDMgr_s', 0x2080, 'ii', limit=2)


@case('FE_SetAlphaModifier', 'ffff', False)
def _(e): return [e.w() for _ in range(4)]


@case('Displ_GetFrameBufferInformation', 'ii')
def _(e): return [e.alloc(4), e.alloc(4)]


@case('ColGlow_AddVertex', 'iii')
def _(e): return [e.alloc(32), e.alloc(12), e.w()]


@case('TG_spGetCurrentTextureGroupManager')
def _(e): e.ptr('TG_sgspCurrentTextureGroupManager', 12); return []


def _tg(e):
    m = e.ptr('TG_sgspCurrentTextureGroupManager', 12)
    e.poke(m, e.alloc(64 * 8))
    return e.rng.randrange(64)


@case('TG_spGetTextureGroup', 'i')
def _(e): return [_tg(e)]


@case('TG_vSetTextureGroupIDOffset', 'ii', False)
def _(e): return [_tg(e), e.w()]


@case('Kernel_ReturnActorList')
def _(e): e.scramble('gFirstActorInList', 4); return []


@case('Kernel_AddEndList', 'i', False)
def _(e):
    e.scramble('gFirstActorInList', 4)
    e.poke(e.where['gLastActorInList'], e.rng.choice((0, e.alloc(0xC0))))
    return [e.alloc(0xC0)]


@case('UActBase_DeleteMail', 'ii', False)
def _(e): return [e.alloc(0x100), e.rng.randrange(4)]


@case('MemCrd_GetLastCommandStatus')
def _(e): e.scramble('gMemCrdManager', 0x8A0); return []


@case('MemCrd_ScanAllSlots', ret=False)
def _(e): e.scramble('gMemCrdManager', 0x8A0); return []


@case('MemCrd_CheckStatusErrors')
def _(e):
    m = e.scramble('gMemCrdManager', 0x8A0)
    e.poke(m + 0x24, e.rng.choice((0, 1, 2, 3, 0x81, 0xFF)), 1)
    e.poke(e.where['gMemCrd_inited'], e.rng.choice((0, 1, 1, 1, 2, 0x101)))
    return []


@case('AllocPoolMem', 'i')
def _(e):
    p = e.alloc(16)
    e.poke(p + 12, e.rng.choice((0, e.alloc(16))))
    e.poke(p + 10, e.rng.choice((0, 1, 0xFFFF, e.w())), 2)
    return [p]


@case('ReturnPoolMem', 'ii', False)
def _(e):
    p = e.alloc(16)
    e.poke(p + 10, e.rng.choice((0, 0xFFFF, e.w())), 2)
    return [p, e.alloc(16)]


@case('getAvailableFileDescriptor')
def _(e):
    b = e.scramble('gOpenFileInfo', 0x90)
    for k in range(4):
        e.poke(b + k * 0x24 + 0x20, e.rng.choice((0, 1, 1, 0x80)), 1)
    return []


@case('File_Close', 'i')
def _(e): e.scramble('gOpenFileInfo', 0x90); return [e.rng.randrange(4)]


@case('File_GetLength', 'i')
def _(e): e.scramble('gOpenFileInfo', 0x90); return [e.rng.randrange(4)]


def _pad(e):
    b = e.scramble('gExtCtrlInfo', 0x58)
    e.scramble('gRdata', 0x40)
    for k in (0, 1):
        if e.rng.random() < .5:
            e.poke(b + k * 0x2C + 2, 0, 1)
    return [e.rng.randrange(2)]


for _n in ('Input_ReadControlPad', 'Input_GetPadType', 'Input_CanPadVibrate'):
    case(_n, 'i')(_pad)


@case('ParticleSystem_GetTexture', 'i')
def _(e): e.scramble('gParticleTextureSource', 0x740); return [e.rng.randrange(-1, 29)]


@case('PowerUp_ClearEffect', 'ii', False)
def _(e):
    t, kind = e.alloc(0x200), e.rng.choice((-1, 0, 3, 127, -128, 255))
    for k in range(4):
        if e.rng.random() < .5:
            e.poke(t + 0x138 + k * 8, kind, 1)
    return [t, kind]


@case('Resources_Add', 'i', False)
def _(e):
    e.scramble('gFirstResource', 4)
    e.poke(e.where['gLastResource'], e.rng.choice((0, e.alloc(0x40))))
    return [e.alloc(0x40)]


@case('Resources_Get', 'ii')
def _(e):
    head = 0
    for _ in range(e.rng.randrange(6)):
        n = e.alloc(0x40)
        e.poke(n + 0x0C, head)
        e.poke(n + 0x1C, e.rng.randrange(3)); e.poke(n + 0x20, e.rng.randrange(3))
        head = n
    e.poke(e.where['gFirstResource'], head)
    return [e.rng.randrange(3), e.rng.randrange(3)]


@case('PR_vClearCurrentBuffer', ret=False)
def _(e):
    e.poke(e.ptr('PR_gspCurrentPrimitiveMgr', 0xD0) + 0x8C, e.rng.randrange(4))
    return []


@case('VA_spListRemove', 'ii')
def _(e):
    ns = [e.alloc(16) for _ in range(e.rng.randrange(1, 5))]
    for k, n in enumerate(ns):
        e.poke(n, ns[(k + 1) % len(ns)]); e.poke(n + 4, ns[k - 1])
    return [ns[0], e.rng.choice(ns)]


@case('DS_vClearCurrentBuffer', ret=False)
def _(e):
    e.poke(e.ptr('DS_gspCurrentDisplayState', 0x620) + 0x614, e.rng.randrange(4))
    return []


@case('DS_spGetUnusedBatchFromPool')
def _(e):
    m, pool = e.ptr('DS_gspCurrentDisplayState', 0x620), e.alloc(8 * 0x800)
    e.poke(m + 0x578, pool); e.poke(m + 0x57C, e.rng.randrange(4))
    for k in range(8):
        e.poke(pool + k * 0x800 + 0x7F0, e.rng.choice((0, 1, M32)) if k < 7 else M32)
    return []


@case('TX_uiFindTextureIndexFromID', 'ii')
def _(e):
    g, n = e.alloc(16), e.rng.randrange(8)
    t = e.alloc(0x48 * 8)
    e.poke(g + 2, n, 2); e.poke(g + 12, t)
    ids = [e.rng.choice((1, 2, 0x8000, 0xFFFF)) for _ in range(8)]
    for k, v in enumerate(ids):
        e.poke(t + k * 0x48 + 0x34, v, 2)
    return [g, e.rng.choice((1, 2, 0x8000, 0xFFFF, 0x10001))]


def _rand(e):
    for n in ('gRandTable', 'gRandTable2'):
        e.scramble(n, 80)
    for n in ('gRandIndexk', 'gRandIndexk2'):
        e.poke(e.where[n], e.rng.randrange(21))
    e.poke(e.where['gRand'], e.w())
    return []


for _n in ('Misc_RandFunc', 'Misc_Rand2', 'Misc_PMRand'):
    case(_n)(_rand)
for _n in ('Misc_SetSeed', 'Misc_InitModule'):
    case(_n, 'i', False)(lambda e: _rand(e) or [e.w()])


@case('Resources_InitModule', ret=False)
def _(e): e.scramble('gFirstResource', 4); e.scramble('gLastResource', 4); return []


def _reslist(e, n=6):
    """Well-formed doubly linked list; -> nodes, first to last."""
    ns = [e.alloc(0x28) for _ in range(e.rng.randrange(n))]
    for k, a in enumerate(ns):
        e.poke(a + 8, e.rng.choice((0, DESTROY)))
        e.poke(a + 0x0C, ns[k + 1] if k + 1 < len(ns) else 0)
        e.poke(a + 0x10, ns[k - 1] if k else 0)
        e.poke(a + 0x1C, e.rng.randrange(3)); e.poke(a + 0x20, e.rng.randrange(1, 4))
    e.poke(e.where['gFirstResource'], ns[0] if ns else 0)
    e.poke(e.where['gLastResource'], ns[-1] if ns else 0)
    return ns


def _reskey(e):
    _reslist(e)
    a = e.alloc(0x28)
    e.poke(a + 0x1C, e.rng.randrange(3)); e.poke(a + 0x20, e.rng.randrange(1, 4))
    return [a]


case('Resources_IsAlreadyThere', 'i')(_reskey)
case('Resources_UpdateOldResourceTime', 'i', False)(_reskey)
case('Kernel_DownloadRPNstrings', 'i', False)(_reskey)
case('Resources_CloseModule', ret=False)(lambda e: [_reslist(e)][:0])


@case('Resources_Del', 'i', False)
def _(e): return [e.rng.choice(_reslist(e) or _one(e))]


def _one(e):
    a = e.alloc(0x28)
    for o in (8, 0x0C, 0x10):
        e.poke(a + o, 0)
    return [a]


def _chunks(e):
    n = e.rng.randrange(1, 6)
    b = p = e.alloc(0x400)
    for _ in range(n):
        size = 12 + 4 * e.rng.randrange(8)
        e.poke(p, e.rng.randrange(2)); e.poke(p + 4, size); e.poke(p + 8, e.rng.randrange(3))
        p += size
    return [b, e.rng.choice((p - b, p - b, 0)), e.rng.randrange(2), e.rng.randrange(3)]


case('Resources_GetDataInBuffer', 'iiii')(_chunks)
case('Resources_GetChunkInBuffer', 'iiii')(_chunks)


# LLFileIO

def _files(e):
    b = e.scramble('gOpenFileInfo', 0x90)
    for k in range(4):
        e.poke(b + k * 0x24 + 0x20, e.rng.choice((0, 1, 1)), 1)
    e.poke(e.where['gNumFileOpenRetries'], e.rng.choice((5, 0, 2, -1)))
    e.poke(e.where['gCDstatus'], e.rng.choice((0, 0, 1)))
    e.scramble('gByteToRead', 4)
    e.poke(e.where['gCurUserCallbackFunc'], e.rng.choice((0, FILEDONE, FILEDONE)))


def _name(e):
    a = e.alloc(32)
    e.mem[a:a + 12] = b'DATA.TRK' + bytes(4)
    return a


case('myCDCallbackFunc', 'i', False)(lambda e: _files(e) or [e.rng.choice((0, 1, 1, 0x101, 2))])
case('File_SetAsyncCallbackFunction', 'i', False)(lambda e: [e.w()])
case('File_Open', 'i')(lambda e: _files(e) or [_name(e)])
case('File_ReadAsync', 'iiii')(lambda e: _files(e) or [
    e.rng.randrange(4), e.alloc(16), e.w(), e.w()])
case('File_ReadFile', 'ii', more=2)(lambda e: _files(e) or [_name(e), e.rng.choice((0, e.alloc(4)))])
case('File_InitOnce')(lambda e: _files(e) or [])


# LLInput

def _pads(e):
    b = e.scramble('gExtCtrlInfo', 0x58)
    e.scramble('gRdata', 0x40)
    e.poke(e.where['gFunkyTicks'], 1000); e.poke(e.where['gPAD_LIB_CALL_Limiter'], e.w())
    for n in ('gSCEInited', 'gbDPadEmulation', 'gbAlwaysUseAnalog'):
        e.poke(e.where[n], e.rng.randrange(2), 1)
    for k in (0, 0x2C):
        for off, n, vals in ((0, 1, (0, 1)), (1, 1, (0, 0x41, 0x73)), (2, 1, (0, 1)),
                             (3, 1, (0, 1)), (4, 4, (0, 1, 1)),
                             (8, 4, (0, 0, 0x28, 0x29, 0x46, 0x47, 0x63, 0x63, 5)),
                             (0x0C, 1, (1, 2, 3, 4)), (0x1A, 1, (0, 1, 0xFF)),
                             (0x1B, 1, (0, 1, 0xFF)), (0x1C, 4, (0, 994, 1000, 1010, -1)),
                             (0x20, 4, (0, 994, 1000, 1010, -1)), (0x2A, 1, (0, 1, 1))):
            e.poke(b + k + off, e.rng.choice(vals), n)
    return b


case('Input_InitModule', 'i')(lambda e: _pads(e) and [e.w()])
case('Input_CloseModule', ret=False)(lambda e: [_pads(e)][:0])
case('Input_ResetPad', 'i', False)(lambda e: [_pads(e)])


@case('Input_UpdatePad', 'iiii', False, more=25)
def _(e):
    b, k = _pads(e), e.rng.randrange(2)
    return [k, 0, e.where['gRdata'] + k * 0x20, b + k * 0x2C]


case('Input_Update', ret=False, more=3)(lambda e: [_pads(e)][:0])
case('Input_GetStickInfo', 'i')(lambda e: _pads(e) and [e.rng.randrange(2)])
case('Input_VibrateBuzz', 'ii', False)(lambda e: _pads(e) and [e.rng.randrange(2), e.rng.randrange(2)])
case('Input_VibrateWave', 'ii', False, more=2)(lambda e: _pads(e) and [
    e.rng.randrange(2), e.rng.choice((-5, 0, 1, 255, 256, 9999))])
case('Input_StopAllVibration', ret=False)(lambda e: [_pads(e)][:0])
case('Input_StopVibration', 'i', False)(lambda e: _pads(e) and [e.rng.randrange(2)])
case('Input_SetVibrationStatus', 'ii', False)(lambda e: _pads(e) and [e.rng.randrange(2), e.rng.randrange(2)])


# UKernel

def _pools(e):
    """Two pools with their blocks behind them; -> addresses inside each."""
    inside = []
    for name, size in (('gSmallActorsPool', 0x190), ('gBigActorsPool', 0x210)):
        p = e.alloc(16 + 4 * size)
        e.poke(e.where[name], p)
        e.poke(p + 4, p + 16 + 4 * size)
        free = e.rng.choice((0, 1, 1, 1))
        e.poke(p + 0x0A, free, 2)
        e.poke(p + 0x0C, p + 16 if free else 0)
        e.poke(p + 16, 0)
        inside += [p + 16 + k * size for k in (1, 2, 3)]
    return inside


MAILS = (0x39, 0x3A, 0x3C, 0x3D, 0x3F, 0x40, 0x38, 0x41, 0x42, 0x43, 0x64, 0x65, 0x3B, 0x45,
         1, 0x7F, 0xFF, 0x3C, 0x3D, 0x3E)


def _actors(e):
    where = _pools(e) + [e.alloc(0x210) for _ in range(3)]
    e.rng.shuffle(where)
    ns = where[:e.rng.randrange(6)]
    for k, a in enumerate(ns):
        e.mem[a:a + 0x100] = e.rng.randbytes(0x100)
        e.poke(a + 0xA0, ns[k + 1] if k + 1 < len(ns) else 0)
        e.poke(a + 0xAC, CALLBACK)
        e.poke(a + 0xB0, e.rng.choice((0, -1, 1, 7, 7, -2)))
        for m in range(4):
            e.poke(a + 0xB8 + 2 * m, e.rng.choice(MAILS) if e.rng.random() < .8 else 0, 1)
            e.poke(a + 0xB9 + 2 * m, e.rng.choice((0, 1, 2, 200)), 1)
        e.poke(a + 0xC0, e.rng.choice((1, 2, 0xFFFF)), 2)
        e.poke(a + 0xC4, e.rng.choice((-1, -2, 0, 5, 0x7FFF)), 2)
        e.poke(a + 0xC7, e.rng.choice((1, 2, 0xFF)), 1)
        e.poke(a + 0xC8, e.rng.choice((1, 2, 0xFF)), 1)
        e.poke(a + 0xE0, e.rng.choice((0, e.w())))
    e.poke(e.where['gFirstActorInList'], ns[0] if ns else 0)
    e.poke(e.where['gLastActorInList'], ns[-1] if ns else 0)
    e.poke(e.where['gGeneratedID'], e.rng.randrange(100))
    e.poke(e.where['gMailToResendMask'], e.rng.choice((0, 1, 7, 0x7FFF, 0xFFFF, 0xF0F0)))
    e.scramble('gMailToResendTable', 0x180)
    for n, z in (('gSplitScreen', 1), ('gRPNstrings', 4), ('gLocalPlayers', 4)):
        e.poke(e.where[n], e.rng.choice((0, e.w())), z)
    e.poke(e.where['gLocalPlayers'] + 4, e.rng.choice((0, e.w())))
    return ns


def _anactor(e):
    return e.rng.choice(_actors(e) or [_bare(e)])


def _bare(e):
    a = e.alloc(0x100)
    e.poke(a + 0xAC, CALLBACK)
    return a


case('Kernel_Allocate', 'i')(lambda e: [_actors(e)][:0] + [e.rng.choice((1, 0x18F, 0x190, 0x20F, 0x210, 0x900))])


@case('Kernel_DeAllocate', 'i', False)
def _(e): return [e.rng.choice(_pools(e) + [e.alloc(16), 0x1000])]


for _n, _m in (('Kernel_InitModule', 1), ('Kernel_CloseModule', 2), ('Kernel_ExplodeDeadActors', 1),
               ('Kernel_AllObjectProcessGenericMail', 5), ('Kernel_PurgeList', 3)):
    case(_n, ret=False, more=_m)(lambda e: [_actors(e)][:0])
case('Kernel_AllActorsCallCmd', 'iii', False)(lambda e: [_actors(e)][:0] + [3, e.w(), e.w()])
case('Kernel_DeleteMail', 'ii', False)(lambda e: [_anactor(e), e.rng.randrange(4)])
case('Kernel_Killinstance', 'i', False)(lambda e: [_anactor(e)])


def _init(e):
    _actors(e)
    a = e.alloc(16)
    e.poke(a, CALLBACK)
    return [a]


for _n in ('Kernel_NewActorPtr', 'Kernel_NewActor'):
    case(_n, 'i')(_init)


@case('Kernel_NewActorFromSupAct', 'i')
def _(e):       # no NULL check in the original, so keep a pool block available
    a = _init(e)
    for n in ('gSmallActorsPool', 'gBigActorsPool'):
        p = int.from_bytes(e.mem[e.where[n]:e.where[n] + 4], 'little')
        e.poke(p + 0x0A, 1, 2); e.poke(p + 0x0C, p + 16); e.poke(p + 16, 0)
    e.sizes = (0x100, 0x18F, 0x190, 0x20F)      # sizes a pool can serve
    return a


@case('Kernel_DownloadInstance', 'i', False, more=3)
def _(e):
    _actors(e); _reslist(e)
    key, b = e.rng.randrange(1, 4), e.alloc(0x400)
    act = struct.pack('<III', 0x74414354, 0x2C, key) + bytes(
        [e.rng.choice((0x54, 0x55, 0x60, 0x66, 0x67, 1, 2, 3, 4, 5))]) + e.rng.randbytes(31)
    n = e.rng.randrange(5)
    rsl = struct.pack('<III', 0x6152534C, 12 + 8 * n, key) + b''.join(
        struct.pack('<II', e.rng.randrange(3), e.rng.randrange(4)) for _ in range(n))
    other = struct.pack('<III', 0x74414354, 16, key + 1) + bytes(4)
    parts = [act, rsl, other]
    e.rng.shuffle(parts)
    blob = b''.join(parts)
    e.mem[b:b + len(blob)] = blob
    r = e.alloc(0x28)
    e.poke(r, b); e.poke(r + 0x20, key); e.poke(r + 0x24, len(blob))
    return [r]


def _msgargs(e):
    return [e.rng.choice((1, 2, 0xFF, 0xFFFF)), e.rng.choice((1, 0x3D, 0x7E, 0x66, 0x7F)), e.w()]


for _n in ('Kernel_SendMsgToActor', 'Kernel_SendMsgToGroup', 'Kernel_SendMsgToTeam'):
    case(_n, 'iii', False, more=2)(lambda e: [_actors(e)][:0] + _msgargs(e))
case('Kernel_SendMessageToActor', 'iiii')(lambda e: [_anactor(e), 5, e.w(), e.rng.randrange(2)])
case('Kernel_AddMailToRedeliveryList', 'iii')(lambda e: [_anactor(e), e.w(), e.w()])
case('Kernel_ReadDataFromActor', 'ii')(lambda e: [_actors(e)][:0] + [e.rng.choice((1, 2, 0xFFFF, 9)), e.w()])


# LLTexGrp, LLObj, UObject3D

case('TG_vSetCurrentTextureGroupManager', 'i', False)(lambda e: [e.w()])
case('TG_iGetTextureGroupIDOffset', 'i')(lambda e: [_tg(e)])

NGROUPS, TEXIDS = 40, (0, 1, 2, 3, 4, 5, 6, 7)


def _textures(e, any_id=False):
    """A texture manager whose every group can resolve whatever is asked."""
    m = e.ptr('TG_sgspCurrentTextureGroupManager', 12)
    ents = e.alloc(NGROUPS * 8)
    e.poke(m, ents)
    shared = []
    for _ in range(3):
        g, t, c = e.alloc(0x14), e.alloc(0x48 * len(TEXIDS)), e.alloc(12 * 4)
        e.poke(g + 2, len(TEXIDS), 2); e.poke(g + 0x0C, t); e.poke(g + 0x10, c)
        for k, n in enumerate(TEXIDS):
            e.poke(t + k * 0x48 + 0x34, n, 2)
            e.poke(t + k * 0x48 + 0x44, e.rng.randrange(4), 1)
            e.poke(t + k * 0x48 + 0x31, e.rng.choice((0, 1, 1, 2, -1)), 1)
            e.poke(t + k * 0x48 + 0x45, e.rng.choice((0, 0, 1, 0x80)), 1)
        shared.append(g)
    for k in range(NGROUPS):
        e.poke(ents + k * 8, e.rng.choice(shared)); e.poke(ents + k * 8 + 4, e.rng.randrange(4))
    e.poke(e.ptr('OL_gspCurrentObjMgr', 4), e.rng.choice((0, 0, LOOKUP)))
    return m


def _obf(rng, depth=0):
    """A random OBF file, built from the format notes in llobj.h."""
    count = [0]

    def elem(depth):
        count[0] += 1
        sons = rng.randrange(4) if depth < 3 else 0
        ntex = rng.randrange(4)
        lead = rng.randrange(1, 4)
        data, offs = bytearray(rng.randbytes(16 * lead)), []
        for _ in range(ntex):
            offs.append(len(data) // 4)
            data += struct.pack('<4I', rng.choice(TEXIDS), 0, 6, 0)
            data += struct.pack('<4I', rng.choice((M32, 0, 1, 2, 30)), 0, 0x34, 0)
            data += struct.pack('<4I', rng.getrandbits(11), 0, 0x1B, 0)
            data += struct.pack('<4I', 0, 0, 8, 0) + rng.randbytes(16)
        rng.shuffle(offs)
        head = bytearray(rng.randbytes(0x60))
        struct.pack_into('<hhi', head, 0, sons, ntex, len(data) // 4)
        out = b'ELHE' + struct.pack('<I', 0x60) + bytes(head)
        pad = 4 * rng.choice((0, 0, 1, 3))      # the parser must honour the size field
        out += b'ELTL' + struct.pack('<I', 4 * ntex + pad)
        out += struct.pack('<%di' % ntex, *offs) + bytes(pad)
        out += b'ELDA' + struct.pack('<I', len(data)) + bytes(data)
        return out + b''.join(elem(depth + 1) for _ in range(sons))

    body = elem(depth)
    out = b'OBF ' + struct.pack('<I', 0x103) + b'HEAD' + struct.pack('<Ihhi', 8, count[0], 0, 0) + body
    return out + bytes(-len(out) % 16)


def _chunk(tag, n, body=b''):
    return struct.pack('<4sIii', tag[::-1], 16 + len(body), n, 0) + body


def _o3d(rng):
    """A random o3d file: optional parts, fragments, several models."""
    def gmd(ids):
        body = struct.pack('<4i', *(rng.choice(ids + [31]) for _ in range(4)))
        body += struct.pack('<4i', *(rng.choice(ids + [-1, 31]) for _ in range(4))) + rng.randbytes(0x40)
        return struct.pack('<4sIii', b' dmG', 0x70, 0, rng.choice((0, 0x60))) + body

    def expf():
        n = rng.randrange(3)
        body = b''
        for _ in range(n):
            f = bytearray(rng.randbytes(0x7F0))
            struct.pack_into('<I', f, 0x10, rng.choice(TEXIDS))
            struct.pack_into('<I', f, 0x20, rng.randrange(NGROUPS))
            body += bytes(f)
        return _chunk(b'ExpF', n, body)

    out, used = b'', 0
    parts = rng.choice((0, 0, 1, 2, 3))
    for k in range(max(parts, 1)):
        if parts:
            out += _chunk(b'Part', k + 1)
        ids = list(range(used, used + rng.randrange(1, 3)))
        used += len(ids)
        chunks = [_chunk(b'Obf ', i, _obf(rng, 1)) for i in ids]
        if rng.random() < .9:
            chunks.append(gmd(ids))
        if rng.random() < .5:
            chunks.append(expf())
        if rng.random() < .3:
            chunks.append(_chunk(b'Junk', 0, bytes(16)))
        rng.shuffle(chunks)
        out += b''.join(chunks)
    return out


def _put(e, blob):
    a = e.alloc(len(blob))
    e.mem[a:a + len(blob)] = blob
    return a


def _tree(e):
    """An already-parsed element tree; -> root."""
    def node(depth, parent):
        a, h = e.alloc(0x40), e.alloc(0x60)
        sons = e.rng.randrange(4) if depth < 3 else 0
        ntex = e.rng.randrange(4)
        data, offs = e.alloc(0x40 * 4), e.alloc(16)
        e.poke(h, sons, 2); e.poke(h + 2, ntex, 2)
        for k in range(4):
            e.poke(offs + 4 * k, 16 * k)
            if e.rng.random() < .3:
                e.poke(data + 0x40 * k + 0x10, M32)
        for off, v in ((0x10, h), (0x14, offs), (0x28, data), (0x1C, parent), (0x20, 0)):
            e.poke(a + off, v)
        arr = e.alloc(16)
        e.poke(a + 0x18, arr)
        for k in range(sons):
            s = node(depth + 1, a)
            e.poke(arr + 4 * (sons - 1 - k), s)
            e.poke(s + 0x24, int.from_bytes(e.mem[a + 0x20:a + 0x24], 'little'))
            e.poke(a + 0x20, s)
        return a
    return node(0, 0)


@case('OL_vInitCLUTCache', 'i', False)
def _(e): return [e.alloc(0x450)]


case('OL_vCloseCLUTCache', 'i', False)(lambda e: [e.w()])
case('OL_vInitModule', ret=False)(lambda e: [e.ptr('OL_gspCurrentObjMgr', 4)][:0])
case('OL_vCloseModule', ret=False)(lambda e: [])


@case('OL_spDownloadData', 'i')
def _(e):
    _textures(e)
    e.infallible = True
    r = e.alloc(0x28)
    e.poke(r, _put(e, _obf(e.rng)))
    return [r]


@case('OL_spParseObjectFromStream', 'ii', more=2)
def _(e):
    m = _textures(e)
    e.infallible = True
    return [_put(e, _obf(e.rng)), e.rng.choice((0, m, _textures(e)))]


@case('OL_iReadElementsAndSonAndBuildTree', 'iiii')
def _(e):
    m, s, a = _textures(e), e.alloc(4), e.alloc(4)
    e.poke(s, _put(e, _obf(e.rng)) + 0x18)
    e.poke(a, e.alloc(0x400))
    return [e.alloc(0x40 * 64), m, s, a]


@case('OL_vFreeObject', 'i', False)
def _(e):
    a = e.alloc(16)
    e.poke(a + 8, e.rng.choice((0, 0x300100)))
    return [a]


case('OL_vForceElementAndSonsTexturing', 'ii', False)(lambda e: [_tree(e), e.rng.randrange(2)])
case('OL_vSetElementAndSonsFlags', 'iii', False)(lambda e: [_tree(e), e.rng.getrandbits(8), e.rng.randrange(2)])


@case('OL_eTestBoundingSphere', 'iifi', more=20)
def _(e):
    f = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]
    pick1, any1 = e.rng.choice, e.rng.uniform
    c, v = e.alloc(16), e.alloc(0x500)
    near, r = pick1((1.0, 0.25, 10.0)), pick1((0, 1.5, 3, any1(0, 40)))
    z = pick1((near + r, near - r, 2048 - r, 2048.5 - r, any1(0, 60), any1(0, 60)))  # edges
    for k, w in enumerate((pick1((0, r, -r, any1(-60, 60))), pick1((0, r, -r, any1(-60, 60))), z)):
        e.poke(c + 4 * k, f(w))
    e.poke(v + 0x4AC, f(near))
    for k in range(12):
        e.poke(v + 0x4C0 + 4 * k, f(pick1((1.0, 0.0, any1(.3, 1)))))
    return [c, v, f(r), e.rng.randrange(3)]


@case('Object3D_CloseModule', ret=False)
def _(e):
    e.ptr('spO3D_RestoreEnvironmentStatesBatch_s', 0x800)
    e.ptr('DS_gspCurrentDisplayState', 0x620)
    return []


@case('Object3D_ParseO3D', 'iii', False)
def _(e):
    o, t = e.alloc(0x70), e.alloc(32 * 4)
    e.poke(o + 0x0C, e.rng.choice((0, 0x60, 0x200)))
    for k in range(32):
        e.poke(t + 4 * k, e.rng.choice((0, e.alloc(16))))
    for k in range(4):
        e.poke(o + 0x10 + 4 * k, e.rng.randrange(32)); e.poke(o + 0x20 + 4 * k, e.rng.randrange(-2, 32))
    return [o, e.w(), t]


@case('Object3D_InitFragmentVIFHeaders', 'i', False)
def _(e):
    _textures(e)
    n = e.rng.randrange(4)
    a = e.alloc(0x10 + 0x7F0 * n)
    e.poke(a + 8, n)
    for k in range(n):
        e.poke(a + 0x20 + 0x7F0 * k, e.rng.choice(TEXIDS))
        e.poke(a + 0x30 + 0x7F0 * k, e.rng.randrange(NGROUPS))
    return [e.rng.choice((0, a, a, a))]


def _o3dfile(e):
    _textures(e)
    e.infallible = True
    if e.files and e.rng.random() < .3:
        blob = e.files[e.rng.randrange(len(e.files))]
    else:
        blob = _o3d(e.rng)
    return _put(e, blob), len(blob)


@case('Object3D_ParseData', 'iii', more=2)
def _(e):
    a, n = _o3dfile(e)
    return [a, n, e.w()]


def _parsed(e):
    """Chunks as they look after parsing, for the dispose functions."""
    out = b''
    for _ in range(e.rng.randrange(1, 6)):
        o = e.alloc(16)
        e.poke(o + 8, e.rng.choice((0, 0x300100)))
        body = bytes(16 * e.rng.randrange(3))
        out += struct.pack('<4sIiI', e.rng.choice((b' fbO', b' dmG', b'traP')), 16 + len(body), 0, o) + body
    return out


@case('Object3D_DisposeMemUsedByObject3D', 'ii', False)
def _(e):
    b = _parsed(e)
    return [_put(e, b), len(b)]


def _array(blobs):
    n = len(blobs)
    head = struct.pack('<4I', 0, 0x10 + 8 * n + 8 * (n & 1), n, 0)
    head += b''.join(struct.pack('<II', len(b), 0) for b in blobs) + bytes(8 * (n & 1))
    return head + b''.join(blobs)


@case('Object3D_DisposeStreamedData', 'i', False)
def _(e):
    r = e.alloc(0x28)
    if e.rng.random() < .5:
        e.poke(r + 0x1C, 0x6F336461)
        e.poke(r, _put(e, _array([_parsed(e) for _ in range(e.rng.randrange(4))])))
    else:
        b = _parsed(e)
        e.poke(r + 4, _put(e, b)); e.poke(r + 0x24, len(b))
    return [r]


@case('Object3D_DownloadDataArray', 'i', False)
def _(e):
    _reslist(e); _textures(e)
    e.infallible = True
    r = e.alloc(0x28)
    e.poke(r, _put(e, _array([_o3d(e.rng) for _ in range(e.rng.randrange(4))])))
    return [r]


def _carslots(e):
    """The front end's manager, with its car slots in random states."""
    m, rng = e.alloc(0xA10), e.rng
    e.poke(e.where['pFEndData'], m)
    e.poke(m, rng.choice((1200, 1700, 1800, 1300)), 2)
    for k in range(3):
        for o, v in ((0, 2), (1, 2), (2, 2), (3, 2), (4, 3)):
            e.poke(m + 0x72C + 0x14 * k + o, rng.randrange(v), 1)
    for o in (0x790, 0x791):
        e.poke(m + o, rng.choice((-1, 0, 1)), 1)
    e.poke(e.where['gFEndVRAMLoc'], rng.randrange(3), 1)


@case('FE_DownloadCarObject', 'ii', False, more=2)
def _(e):
    _carslots(e)
    r = e.alloc(0x28)
    e.poke(r, e.alloc(0x100)); e.poke(r + 8, DESTROY)
    return [e.rng.choice((0, r, r, r)), e.rng.choice((9999, 10000, 10003, 10003, 0xFFFFFFFF))]


@case('Object3D_DownloadData', 'i', False, more=2)
def _(e):
    _reslist(e); _carslots(e)
    a, n = _o3dfile(e)
    r = e.alloc(0x28)
    e.poke(r, a); e.poke(r + 0x24, n)
    e.poke(r + 0x20, e.rng.choice((1, 6001, 9999, 10000, 10003, 10003, -1)))
    e.poke(e.where['gInFrontEnd'], e.rng.randrange(2), 1)
    e.poke(e.where['gDiscardComingCarData'], e.rng.choice((0, 0, 1)), 1)
    e.poke(e.where['gResourceContext'] + 12, e.rng.randrange(4))
    for k in range(4):
        e.poke(e.where['gOrderedCarResourcesToLoad'] + k, e.rng.randrange(6), 1)
    for k in range(6):
        e.poke(e.where['gCarSetup'] + 8 * k + 1, e.rng.choice((-1, 0, 1)), 1)
        e.poke(e.where['gCarSetup'] + 8 * k + 2, e.rng.randrange(4), 1)
        e.poke(e.where['pDriverID'] + 0x1C * k + 9, e.rng.randrange(7), 1)
    e.ptr('PN_gspCurrentPlayerNameTextureMgr', 0x70)
    return [r]


@case('Object3D_GetBreakableParts', 'iii', False)
def _(e):
    n = e.rng.randrange(1, 5)
    o, parts = e.alloc(0x70), e.alloc(0x10 + 0x20 * n)
    e.poke(o + 0x0C, parts); e.poke(parts, n)
    for k in range(8):
        el, sons = e.alloc(0x40), e.alloc(4 * n)
        e.poke(el + 0x18, sons)
        for j in range(n):
            s, h = e.alloc(0x40), e.alloc(0x70) + 8     # sphere lands 16-aligned
            e.poke(sons + 4 * j, s); e.poke(s + 0x10, h)
        e.poke(o + 0x10 + 4 * k, 0 if k > 3 and e.rng.random() < .4 else el)
    return [o, e.rng.choice((-1, e.rng.randrange(n))), e.alloc(0x80 * n)]


# UObject

case('Object_InitModule', ret=False)(lambda e: [])
case('Object_CloseModule', ret=False)(lambda e: [])


@case('Object_Close', 'i', False)
def _(e):
    o = e.alloc(0x80)
    e.poke(o + 0x7C, e.rng.choice((0, 0x300100)))
    return [o]


# UTwister

def _flt(e, lo, hi):
    return word(e.rng.uniform(lo, hi))


def _vec(e, a, r, w=0.0):
    for k in range(3):
        e.poke(a + 4 * k, _flt(e, -r, r))
    e.poke(a + 12, word(w))


def _twister(e):
    """A twister in a plausible state, sometimes dying or touching down."""
    t, rng = e.alloc(0x360), e.rng
    e.poke(t, rng.choice((0, 0, 1, 2, 3, 0x40000000)))
    for k in range(4):
        _vec(e, t + 0x10 + 16 * k, 20.0, k == 3)
        e.poke(t + 0x340 + 4 * k, _flt(e, 0, 10)); e.poke(t + 0x350 + 4 * k, _flt(e, -9, 9))
    e.poke(t + 0x50, rng.choice((0, e.alloc(0x40))))
    for o in range(0x54, 0x64, 4):
        e.poke(t + o, rng.choice((0, e.alloc(0x120))))
    e.poke(t + 0x64, rng.randrange(3), 1)
    e.poke(t + 0x68, _flt(e, .05, 3))
    e.poke(t + 0x70, rng.choice((0, e.alloc(16))))
    if e.mem[t + 0x70:t + 0x74] != bytes(4):    # a surface past 19 has no entry to read
        e.poke(int.from_bytes(e.mem[t + 0x70:t + 0x74], 'little') + 0xB,
               rng.randrange(20 if any(e.mem[t + 0x60:t + 0x64]) else 40), 1)
    e.poke(t + 0x78, _flt(e, .5, 3)); e.poke(t + 0x7C, _flt(e, -.1, 2))
    for o, r in ((0x80, 20.0), (0x90, 20.0), (0xA0, rng.choice((.5, 3.0))), (0xB0, 2.0), (0xC0, rng.choice((.5, 3.0)))):
        _vec(e, t + o, r)
    for o in (0xD0, 0xD4, 0xD8):
        e.poke(t + o, _flt(e, -1, 1))
    e.poke(t + 0xDC, _flt(e, 5, 9)); e.poke(t + 0xE0, rng.choice((0, _flt(e, 0, .05), _flt(e, 0, 4.6))))
    e.poke(t + 0xE4, _flt(e, 1, 4)); e.poke(t + 0xE8, _flt(e, 1, 4))
    e.poke(t + 0xEC, _flt(e, 0, 1)); e.poke(t + 0xF0, _flt(e, 1, 3))
    e.poke(t + 0xF4, rng.choice((0, 77, 128)), 1)
    return t


@case('Twister_Create', 'iii')
def _(e):
    e.poke(e.where['gpTwister'], e.rng.choice((0, _twister(e))))
    prev = 0
    for k in (*range(5001, 5005), *range(5050, 5066)):      # its models, which it does not check for
        a, o = e.alloc(0x28), e.alloc(0x70)
        e.poke(a, o); e.poke(a + 0x0C, prev); prev = a
        e.poke(a + 0x1C, 0x6F336420); e.poke(a + 0x20, k)
        e.poke(o + 0x10, _tree(e))
    e.poke(e.where['gFirstResource'], prev)
    sines = e.alloc(0x10000)                    # for the dust's first burst
    e.mem[sines:sines + 0x10000] = _SINES
    e.poke(e.where['MA_fpSinTable_g'], sines)
    at = e.alloc(16)
    _vec(e, at, 50.0, 1.0)
    return [e.rng.choice((0, e.alloc(0x40))), e.rng.randrange(3), at]


@case('Twister_Update', 'if', False, 4)
def _(e):
    e.poke(e.where['gGlobalsBuffer'], e.alloc(0x40)); e.poke(e.top - 0x50 + 0x34, e.rng.randrange(-1, 4))
    t, rng, prev = _twister(e), e.rng, 0
    e.poke(e.where['gpTwister'], t)
    e.poke(e.where['gUOffset'], _flt(e, 0, .6))
    e.poke(e.where['FA_spCurrentFadeMgr_g'], e.alloc(4))
    e.infallible = True
    for _k in range(rng.randrange(1, 5)):
        a = e.alloc(0x110)
        x, y, z = (single(int.from_bytes(e.mem[t + 0x90 + 4 * k:t + 0x94 + 4 * k], 'little')) for k in range(3))
        r = rng.choice((.03, 3.0, 9.0))
        at = [word(v + rng.uniform(-r, r)) for v in (x, y - 2, z)] + [word(1.0)]
        e.poke(a + 0xA0, prev); prev = a
        e.poke(a + 0xC6, rng.randrange(4), 1); e.poke(a + 0xC8, rng.randrange(3), 1)
        e.poke(a + 0xAC, CALLBACK)
        for k, v in enumerate(at):
            e.poke(a + 0x40 + 4 * k, v)
        car, body = 0, e.alloc(0x170)
        if rng.random() < .75:
            car = e.alloc(0xA00)
            e.poke(car + 0xC, body)
            e.poke(car + 0x1C, rng.choice((0, 0, 0, 1, 0x01000000, 0x00800000)))
            _vec(e, body + 0x10, 5.0); _vec(e, body + 0x80, 5.0)
            for k, v in enumerate(at):
                e.poke(body + 0xD0 + 4 * k, v)
            e.poke(body + 0x144, rng.choice((0, 0, 0, 1))); e.poke(body + 0x164, _flt(e, 1000, 4000))
        e.poke(a + 0xA8, car)
    e.poke(e.where['gFirstActorInList'], prev)
    dt = _flt(e, .01, .04)
    if rng.random() < .3:           # below zero the alpha conversion is undefined
        e.poke(t + 0x68, dt)
    return [t, dt]


@case('Twister_Render', 'i', False)
def _(e):
    t, rng = _twister(e), e.rng
    e.infallible = True
    camera, mgr, ds = e.alloc(0x300), e.alloc(0x30), e.alloc(0x640)
    for m in range(0, 0x300, 0x40):
        for k in range(4):
            _vec(e, camera + m + 16 * k, 2.0, k == 3)
    e.poke(e.where['gpCurrentCamera'], camera); e.poke(e.where['VP_spCurrentVUPacketMgr_g'], mgr)
    for k, fn in enumerate((DESTROY, ADDSEQ, DESTROY, DESTROY)):
        e.poke(e.where['spVUPacketFormats_g'] + 0x10 + 4 * k, fn)
    e.poke(mgr + 0xC, e.where['spVUPacketFormats_g'] + 0x10)
    e.poke(e.where['DS_gspCurrentDisplayState'], ds)
    for k in range(8):
        e.poke(ds + 0x50 * k + 0x40, rng.randrange(2), 1)
    e.poke(ds + 0x570, e.alloc(0x100)); e.poke(ds + 0x608, rng.randrange(3))
    e.poke(ds + 0x610, rng.randrange(99)); e.poke(ds + 0x614, rng.randrange(2))
    e.poke(e.where['DL_sgspCurrentDisplayListMgr'], e.alloc(0x2C))
    _textures(e)
    e.poke(e.where['gParticleTextureSource'] + 0x40 + 0x30, e.alloc(0x48))
    last, frame = rng.randrange(2), rng.randrange(1000)
    e.poke(e.where['iLastTwisterRenderedBuffer'], last)
    e.poke(e.where['xpLastTwisterRenderedBuffer'], e.where['xpTwisterRenderBuffer'] + 16000 * last)
    e.poke(e.where['iLastTwisterRenderedFrame'], frame)
    e.poke(e.where['gFrameIndex'], frame + rng.choice((0, 1, 1)))
    e.poke(e.where['gUOffset'], _flt(e, 0, .5))
    return [t]


def _stars(e, n):
    """The star manager with `n` twinkling stars, and the vParticle format."""
    rng = e.rng
    e.infallible = True
    # Star.position.w is copied from a word of stack the original never sets.
    e.mem[STACK - 0x1000:STACK] = bytes(0x1000)
    mgr, vp, stars = e.alloc(0x18), e.alloc(0x30), e.alloc(0x80 * n)
    for k, v in enumerate((e.alloc(0x100), rng.choice((0, 9, 1200)), n, stars, stars, rng.choice((0, 1, 1, 1)))):
        e.poke(mgr + 4 * k, v)
    e.poke(vp + 0x20, e.alloc(0x100)); e.poke(vp + 0x24, rng.randrange(999))
    e.poke(e.where['ST_spCurrentStarMgr_g'], mgr); e.poke(e.where['VP_spCurrentVUPacketMgr_g'], vp)
    for k, fn in enumerate((DESTROY, STARSEQ, STARINIT, STARINIT)):
        e.poke(e.where['spVUPacketFormats_g'] + 0x40 + 4 * k, fn)
    table = e.alloc(0x10000)
    for k in (0, 0x1000):
        e.poke(table + 4 * k, _flt(e, -1, 1))
    e.poke(e.where['MA_fpSinTable_g'], table)
    e.poke(e.where['gfTrackSkyRadius'], _flt(e, 100, 900)); _vec(e, e.where['gxTrackSkyCenter'], 50.0)
    return mgr


def _display(e):
    """A viewport, its camera and the display state."""
    rng = e.rng
    view, viewport, camera, ds = e.alloc(0x40), e.alloc(0x119C), e.alloc(0x5C0), e.alloc(0x640)
    for k in range(0, 0x5C0, 4):
        e.poke(camera + k, _flt(e, -3000, 3000))
    e.poke(viewport, camera); e.poke(viewport + 0x1194, rng.randrange(2))
    e.poke(e.where['VM_gspCurrentViewportMgr'], view)
    for k in range(0, 0x40, 4):
        e.poke(view + k, viewport)
    e.poke(e.where['DS_gspCurrentDisplayState'], ds)
    for k in range(8):
        e.poke(ds + 0x50 * k + 0x40, rng.randrange(2), 1)
    e.poke(ds + 0x570, e.alloc(0x100)); e.poke(ds + 0x608, rng.randrange(3))
    e.poke(ds + 0x610, rng.randrange(99)); e.poke(ds + 0x614, rng.randrange(2))
    e.poke(e.where['DL_sgspCurrentDisplayListMgr'], e.alloc(0x2C))
    return camera, ds


@case('ST_vUpdateDynamicStars', '', False)
def _(e): _stars(e, e.rng.randrange(6)); return []


@case('ST_iGenerateVUStarsData', 'iii')
def _(e): return [_stars(e, e.rng.randrange(6)) + 8, e.rng.choice((0, e.alloc(0x100))), e.rng.randrange(999)]


@case('ST_vGenerateStarsParticles', 'i', False)
def _(e): return [_stars(e, e.rng.randrange(6)) + 8]


@case('ST_vGenerateStarsData', 'i', False)
def _(e): _stars(e, 1); return [e.rng.randrange(4)]


@case('ST_vGenerateStars', 'i', False)
def _(e): _stars(e, 1); return [e.rng.randrange(4)]


@case('ST_vAddStarsToDisplayList', '', False)
def _(e):
    _stars(e, e.rng.randrange(6))
    _display(e)
    _textures(e)
    return []


# UVUPkt.c
@case('vParticle_AddDataSequence', 'i', False, 4)
def _(e):
    rng = e.rng
    mgr, seq, n = e.alloc(0x30), e.alloc(8), rng.choice((0, 1, 5, 60, 150, 300))
    e.poke(seq, n); e.poke(seq + 4, e.alloc(0x80 * n))
    buf = rng.randrange(2)
    used = rng.choice((0, 0, 3, 90, 200, 0xDE, 0xDF))
    start = 0x70000000 + 0x2000 * buf
    for k, v in ((0, buf), (4, start), (8, start + 16 * (used + 4)), (0x14, used), (0x18, rng.choice((0, used, 0xDF))),
                 (0x20, rng.randrange(2)), (0x24, rng.randrange(9999))):
        e.poke(mgr + k, v)
    e.poke(mgr + 0x1C, rng.randrange(2), 1); e.poke(mgr + 0x1D, rng.randrange(2), 1)
    if e.mem[mgr + 0x20:mgr + 0x24] != bytes(4):
        e.poke(mgr + 0x20, e.alloc(0x10000))
    e.poke(DMAREGS + 0x1010, 0x100)     # D_STAT: a copy that is running has just finished
    e.poke(e.where['VP_spCurrentVUPacketMgr_g'], mgr)
    return [seq]


# UMoon.c
_SINES = struct.pack('<16384f', *(math.sin(math.pi * k / 8192) for k in range(16384)))


def _moon(e):
    """The sine table and the packet format the moon is drawn with."""
    for k, fn in enumerate((DESTROY, MOONSEQ, DESTROY, DESTROY)):
        e.poke(e.where['spVUPacketFormats_g'] + 0x20 + 4 * k, fn)
    table = e.alloc(0x10000)
    e.mem[table:table + 0x10000] = _SINES
    e.poke(e.where['MA_fpSinTable_g'], table)


@case('MO_vAddMoonAndAssociatedGlowToDisplaylist', 'ii', False)
def _(e):
    rng = e.rng
    e.infallible = True
    camera, _state = _display(e)
    e.poke(camera + 0x5B4, rng.randrange(4)); e.poke(camera + 0x5B8, _flt(e, -100, 100))
    for k in range(0x180, 0x1C0, 4):    # keeps the distance, and so the glow, moderate
        e.poke(camera + k, _flt(e, -2, 2))
    e.poke(e.where['PR_gspCurrentPrimitiveMgr'], e.alloc(0xD0))
    e.poke(e.where['VP_spCurrentVUPacketMgr_g'], e.alloc(0x30))
    _moon(e)
    _textures(e)
    position, color = e.alloc(16), e.alloc(16)
    _vec(e, position, 900.0, 1.0)
    for k in range(4):
        e.poke(color + 4 * k, _flt(e, 0, 1))
    return [position, color]


# ULightng.c
def _bolt(e, points):
    """A bolt with room for `points` points."""
    bolt = e.alloc(0x80)
    for k in range(0, 0x40, 4):
        e.poke(bolt + k, _flt(e, -2, 2))
    e.poke(bolt + 0x60, e.alloc(16 * points)); e.poke(bolt + 0x64, points); e.poke(bolt + 0x68, points)
    return bolt


@case('Lightning_CreateBoltReferenceFrame', 'iiif', False)
def _(e):
    a, b, axis = e.alloc(16), e.alloc(16), e.rng.randrange(4)
    _vec(e, a, 50.0, 1.0); _vec(e, b, 50.0, 1.0)
    if axis < 3:                        # nearly along one of the axes
        for k in range(3):
            e.poke(b + 4 * k, int.from_bytes(e.mem[a + 4 * k:a + 4 * k + 4], 'little'))
        e.poke(b + 4 * axis, _flt(e, 60, 90))
    else:                               # half way between x and y, the only way to the last branch
        for k in range(4):
            e.poke(a + 4 * k, word(0.0)); e.poke(b + 4 * k, word(5.0 if k < 2 else 0.0))
    return [e.alloc(0x40), a, b, _flt(e, .1, 3)]


@case('Lightning_GenerateBolt', 'if', False, 4)
def _(e): _rand(e); return [_bolt(e, e.rng.choice((2, 3, 8, 20, 60, 120))), _flt(e, .1, 3)]


@case('Lightning_RenderBolt', 'ii', False, 4)
def _(e):
    rng, w = e.rng, e.where
    e.infallible = True
    camera, _state = _display(e)
    for m in range(0, 0x400, 0x40):     # the matrices: small
        for k in range(16):
            e.poke(camera + m + 4 * k, _flt(e, .9, 1.1) if k % 5 == 0 else _flt(e, -.05, .05))
    off = rng.choice((2000.0, 2000.0, 2000.0, 9000.0))      # sometimes off the screen
    e.poke(camera + 0x170, word(off)); e.poke(camera + 0x174, word(off)); e.poke(camera + 0x17C, word(1.0))
    e.poke(camera + 0x4AC, word(rng.choice((.01, .01, .01, 90.0))))
    system, bolt = e.alloc(0xA8), _bolt(e, rng.choice((1, 2, 5, 9, 9)))
    for k in range(16):                 # the bolt's frame and its parent's
        e.poke(bolt + 4 * k, _flt(e, .9, 1.1) if k % 5 == 0 else _flt(e, -.05, .05) if k % 4 < 3 else 0)
    parent = e.alloc(0x40)
    e.mem[parent:parent + 0x40] = e.mem[bolt:bolt + 0x40]
    points = int.from_bytes(e.mem[bolt + 0x60:bolt + 0x64], 'little')
    for k in range(int.from_bytes(e.mem[bolt + 0x68:bolt + 0x6C], 'little')):
        _vec(e, points + 16 * k, .2, 1.0)
    e.poke(bolt + 0x6C, _flt(e, 0, 1)); e.poke(bolt + 0x70, _flt(e, .2, 1))
    e.poke(bolt + 0x78, rng.choice((0, 0, 0, 0, 2, 1)))
    e.poke(system + 0x10, parent); e.poke(system + 0x30, rng.choice((0, 1, 2, 3, 3)))
    for end in (0x38, 0x68):
        e.poke(system + end, rng.choice((13, 1, 4, 7)))
        e.poke(system + end + 4, _flt(e, .1, 3))
    glows = e.ptr('gCurrentGlowDefsThisFrame', 0x1E10)
    e.poke(glows + 0x1E00, rng.choice((0, 5, 158, 159, 160)))
    e.poke(e.where['gpCurrentCamera'], camera); e.poke(e.where['VP_spCurrentVUPacketMgr_g'], e.alloc(0x30))
    for k, fn in enumerate((DESTROY, BOLTSEQ, DESTROY, DESTROY)):
        e.poke(e.where['spVUPacketFormats_g'] + 0x50 + 4 * k, fn)
    _textures(e)
    e.poke(w['gParticleTextureSource'] + 20 * 0x40 + 0x30, e.alloc(0x48))
    return [system, bolt]


# UTrkMap.c
def _trackmap(e):
    """A track map on a display, the networks, and the cars and players on it."""
    rng = e.rng
    e.infallible = True
    _display(e)
    _textures(e)
    _moon(e)
    prims = e.ptr('PR_gspCurrentPrimitiveMgr', 0xD0)
    mgr = e.ptr('TM_spCurrentTrackMapMgr_g', 0x6D0)
    for k in range(0x10, 0x6D0, 4):
        e.poke(mgr + k, _flt(e, -2, 2))
    e.poke(mgr + 0x10 + 0x10, 0); e.poke(mgr + 0x330 + 0x10, 1)     # the viewports' numbers
    e.poke(mgr + 0x654, rng.randrange(0x10000))
    e.poke(mgr + 4, e.alloc(0x100)); e.poke(mgr + 8, rng.randrange(4000))
    nets = []
    for k in range(rng.randrange(1, 5)):
        count = rng.choice((3, 4, 12, 30))
        net = e.alloc(4 + 0x20 * count)
        w, h, d = rng.choice(((900, 40, 500), (500, 40, 900), (200, 900, 300)))
        e.poke(net, rng.choice((0, 1, 1, 2)), 2); e.poke(net + 2, count, 2)
        for i in range(count):
            node, t = net + 4 + 0x20 * i, 2 * math.pi * i / count
            e.poke(node, word(w * math.cos(t) + rng.uniform(-50, 50)))
            e.poke(node + 4, _flt(e, -h, h))
            e.poke(node + 8, word(d * math.sin(t) + rng.uniform(-50, 50)))
            e.poke(node + 0xC, _flt(e, 1, 12))
            e.poke(node + 0x10, (i + 1) % count, 2)
            e.poke(node + 0x14, rng.randrange(0x8000) << 1 | (i == 1), 2)
        nets.append(net)
        e.poke(e.where['gNetworkList'] + 4 * k, net)
    e.poke(e.where['gNumNetworks'], len(nets))
    e.poke(mgr, rng.choice(nets))
    cars = [e.alloc(0x160) for _ in range(rng.randrange(1, 9))]    # there is room for 8 dots
    for k, car in enumerate(cars):
        _vec(e, car + 0x40, 900.0, 1.0)
        e.poke(car + 0xC8, rng.randrange(8), 1)
        e.poke(e.where['gCarList'] + 4 * k, car)
    e.poke(e.where['gNumCarsInRace'], len(cars))
    for k in range(2):
        e.poke(e.where['gCameraTarget'] + 0x14 * k, rng.choice(cars))
    return mgr, prims


@case('TM_vBuildTrackMapDataFromNetwork', '', False)
def _(e):
    _trackmap(e)
    vp = e.alloc(0x30)
    e.poke(vp + 0x1D, e.rng.randrange(2), 1)
    e.poke(DMAREGS + 0x1010, 0x100)     # D_STAT: a copy that is running has just finished
    e.poke(e.where['VP_spCurrentVUPacketMgr_g'], vp)
    return []


@case('TM_vLocalRenderTrackMap', 'i', False)
def _(e):
    mgr, _prims = _trackmap(e)
    if e.rng.randrange(4) == 0:
        e.poke(e.where['PR_gspCurrentPrimitiveMgr'], 0)
    return [mgr + 0x10]


@case('TM_vRenderCarDots', 'i', False)
def _(e): return [_trackmap(e)[0] + 0x10 + 0x320 * e.rng.randrange(2)]


@case('TM_vRenderTrackMap', 'i', False)
def _(e):
    mgr, _prims = _trackmap(e)
    if e.rng.randrange(6) == 0:
        e.poke(mgr, 0)
    return [e.rng.randrange(2)]


# USunFlr.c

def _sun(e):
    """A sun-flare manager whose sun is usually on the screen, and a display."""
    rng, w = e.rng, e.where
    e.infallible = True
    camera, _state = _display(e)
    mgr, glows = e.alloc(0x1BC0), e.alloc(0x1E10)
    e.poke(w['SF_spCurrentSunFlareMgr_g'], mgr); e.poke(w['gCurrentGlowDefsThisFrame'], glows)
    e.poke(glows + 0x1E00, rng.choice((0, 0, 150, 158, 160)))
    e.poke(w['PR_gspCurrentPrimitiveMgr'], e.alloc(0xD0))
    for m in range(0x140, 0x300, 0x40):                 # the matrices: nearly the identity
        for k in range(16):
            e.poke(camera + m + 4 * k, _flt(e, .9, 1.1) if k % 5 == 0 else _flt(e, -.05, .05) if k % 4 < 3 else 0)
    width, height = rng.choice((256.0, 512.0)), rng.choice((112.0, 224.0))
    for off, v in ((0x420, 0.0), (0x424, 0.0), (0x430, width), (0x434, height), (0x438, 0.0), (0x43C, height),
                   (0x450, width / 2), (0x454, height / 2), (0x490, 1.0), (0x494, .5), (0x4B8, .7), (0x4BC, .5)):
        e.poke(camera + off, word(v))
    for k, v in enumerate((rng.uniform(-width, width) / 1.8, rng.uniform(-height, height) / 1.8,
                           rng.choice((9000.0, 400000.0, 9000000.0, 9000000.0, -500.0)), 1.0)):
        e.poke(mgr + 4 * k, word(v))
    for k in range(4):
        e.poke(mgr + 0x10 + 4 * k, _flt(e, 0, 1.3))
    for off, stride, room in ((0x1920, 0x90, 2), (0x1924, 0x190, 6), (0x1928, 0xB50, 45)):
        lists = e.alloc(3 * stride)
        e.poke(mgr + off, lists)
        for q in range(3):
            e.poke(lists + q * stride + 0x40 * room, rng.randrange(min(room, 5) + 1))
            for k in range(room):
                a = lists + q * stride + 0x40 * k
                bright = rng.choice((1.4, 9.0))         # some components get clamped
                for f in range(8):
                    e.poke(a + 4 * f, _flt(e, 0, bright))
                e.poke(a + 0x20, _flt(e, -1, 1)); e.poke(a + 0x24, _flt(e, .1, 1)); e.poke(a + 0x28, _flt(e, .1, 1))
                e.poke(a + 0x2C, _flt(e, 0, 6)); e.poke(a + 0x34, rng.randrange(2), 1)
    e.poke(mgr + 0x192C, rng.randrange(3), 1)
    e.poke(mgr + 0x1934, _flt(e, .2, 1.5)); e.poke(mgr + 0x1944, _flt(e, .01, .02))
    for k in range(3):
        e.poke(mgr + 0x1938 + 4 * k, _flt(e, 0, .5))
    e.poke(mgr + 0x1948, rng.choice((3, 14, 42))); e.poke(mgr + 0x194C, rng.randrange(3))
    for q in range(2):
        z, x, y = mgr + 0x1980 + 0x100 * q, rng.randrange(8), rng.randrange(5)
        for off, v in ((0xA4, x), (0xA8, y), (0xAC, rng.randrange(9 - x)), (0xB0, rng.randrange(6 - y)),
                       (0xB4, word(width / 2 * rng.uniform(-.2, 2.2))), (0xB8, word(height / 2 * rng.uniform(-.2, 2.2))),
                       (0xBC, rng.choice((0, _flt(e, 0, 1)))), (0xC0, rng.choice((0, _flt(e, 0, 1))))):
            e.poke(z + off, v)
        e.poke(z + 0xC4, rng.choice((0, 0, 0, 1)), 1)
    e.poke(mgr + 0x1B80, rng.choice((0, 1, 1, 1)), 1)
    return mgr


for _n in ('SF_vSaveZBufferInformation', 'SF_vLocalAddSunFlareToDisplayList', 'SF_vCloseModule',
           'SF_vDownloadZBufferData', 'SF_vUpdateSunFlare'):
    @case(_n, '', False, 4)
    def _(e): _sun(e); return []


@case('SF_vAddSaturationPolys', 'fffi', False)
def _(e):
    a = _sun(e) + 0x10
    return [_flt(e, 0, 1), _flt(e, 0, 1), _flt(e, 0, 1), a]


@case('SF_fComputeZBufferCoverage', 'ii', 'd')
def _(e):
    a = _sun(e) + 0x1980
    v = e.alloc(16)
    _vec(e, v, 9.0, e.rng.uniform(.5, 2)); e.poke(v + 8, _flt(e, 0, 1.6e7))
    return [a, v]


@case('SF_vAddSunFlareToDisplayList', '', False)
def _(e):
    a = _sun(e)
    e.poke(a + 0x192C, e.rng.choice((0, 1, 2, 3, 3, 4)), 1)
    _stars(e, 1)
    _moon(e)        # which runs when the kind is 3
    _textures(e)
    return []


@case('SF_vInitModule', 'i', False)
def _(e):
    _sun(e); _stars(e, 1)
    return [e.rng.randrange(3)]


@case('SF_vUpdateAlphaAmplitudeTable', '', False)
def _(e):
    for k in range(11):
        a = e.where['SF_fpSaturationAlphaAmplitudes_s'] + 8 * k
        e.poke(a, e.rng.choice((0, word(1.0), _flt(e, 0, 1)))); e.poke(a + 4, _flt(e, -.01, .01))
    return []


# UVehicle.c

def _vehicle(e):
    """A Vehicle with the objects it always has, and the sine table."""
    v = e.alloc(0xB10)
    e.infallible = True
    body, collision, assembly, car = e.alloc(0x150), e.alloc(0x160), e.alloc(0x790), e.alloc(0x160)
    for off, a in ((0x0C, body), (0x10, collision), (0x14, assembly), (0x9D0, e.alloc(0x20)), (0xA08, car)):
        e.poke(v + off, a)
    e.poke(assembly, e.alloc(0x90))
    e.poke(car + 0x137, e.rng.randrange(8), 1)
    for k in range(8):
        e.poke(e.where['gCarSetup'] + 8 * k + 2, e.rng.choice((0x1E, 0x1F, 0x22, 5)), 1)
    _moon(e)
    return v


def _quarter(e):
    return e.rng.choice((0, _flt(e, -3.2, 3.2), _flt(e, -3.2, 3.2)))


for _n in ('Vehicle_InitExhaustPort', 'Vehicle_InitExhaustPortOnBodyL2'):
    @case(_n, 'iii', False)
    def _(e):
        v, info = _vehicle(e), e.alloc(12)
        exhaust = e.alloc(0x20)
        e.poke(v + 0x9D0, exhaust); e.poke(exhaust, _flt(e, .1, 3))
        a = int.from_bytes(e.mem[v + 0x14:v + 0x18], 'little')
        for o in (a + 0x140, int.from_bytes(e.mem[a:a + 4], 'little')):     # with hot spots
            e.poke(o + 0x70, e.alloc(0x200))
        e.poke(info, e.rng.randrange(8)); e.poke(info + 4, _quarter(e)); e.poke(info + 8, _quarter(e))
        return [v, info, e.alloc(0x30)]


def _powercar(e):
    """A car whose vehicle has a model, skid marks and exhausts, some missing."""
    v, rng = _vehicle(e), e.rng
    at = lambda a: int.from_bytes(e.mem[a:a + 4], 'little')
    car = at(v + 0xA08)
    e.poke(car + 0xEC, v); e.poke(car + 0xA8, v)
    e.poke(v + 0x74, rng.randrange(3))
    data = e.alloc(0x80)
    e.poke(v + 0x7C, data); e.poke(data + 4, _flt(e, 4000, 9000))
    for k in range(5):
        e.poke(data + 0x20 + 4 * k, _flt(e, 0, 40)); e.poke(v + 0x158 + 4 * k, _flt(e, .5, 4))
    e.poke(v + 0x150, rng.randrange(-1, 5), 1); e.poke(v + 0x1B8, _flt(e, .5, 2))
    for k in range(0x60, 0xE0, 4):
        e.poke(at(v + 0x0C) + k, _flt(e, -10, 10))
    model = e.alloc(0x70)
    e.poke(at(at(v + 0x14)) + 0x70, model)
    for k in range(4):
        element = rng.choice((0, e.alloc(0x40)))
        e.poke(model + 0x10 + 4 * k, element)
        if element:
            header, sons, n = e.alloc(0x60), e.alloc(16), rng.randrange(4)
            e.poke(element + 0x10, header); e.poke(header, n, 2); e.poke(element + 0x18, sons)
            for q in range(4):
                son, h = e.alloc(0x40), e.alloc(0x60)
                e.poke(sons + 4 * q, son); e.poke(son + 0x10, h); e.poke(h, 0, 4)
        e.poke(v + 0x8F4 + 4 * k, rng.choice((0, e.alloc(0x640))))
    e.poke(v + 0x960, rng.randrange(3))
    for k in range(2):
        e.poke(v + 0x970 + 0x30 * k, e.alloc(0x160)); e.poke(v + 0x974 + 0x30 * k, rng.choice((0, e.alloc(0x160))))
    e.poke(v + 0x914, rng.choice((0, e.alloc(0x160)))); e.poke(v + 0xA34, rng.choice((0, e.alloc(0x40))))
    e.poke(v + 0x6B0, rng.randrange(2), 1)
    return car, v


@case('Powerup_Activate', 'ii', False, 4)
def _(e):
    car, v = _powercar(e)
    if e.rng.randrange(2):      # an empty exhaust; Powerup_Deactivate has no test for that
        e.poke(v + 0x970, 0)
    return [car, e.rng.randrange(-1, 12)]


@case('Powerup_Deactivate', 'ii', False, 2)
def _(e): return [_powercar(e)[0], e.rng.getrandbits(11)]


def _o3dres(e, key):
    """The one resource: a model with that number."""
    res = e.alloc(0x28)
    e.poke(res, e.alloc(0x70)); e.poke(res + 0x0C, 0)
    e.poke(res + 0x1C, 0x6F336420); e.poke(res + 0x20, key)
    e.poke(e.where['gFirstResource'], res)


def _othercars(e, v):
    """Up to three more cars around v, on either team."""
    at = lambda a: int.from_bytes(e.mem[a:a + 4], 'little')
    cars = [at(v + 0xA08)]
    for _ in range(e.rng.randrange(4)):
        o, body, collision, car = e.alloc(0xB10), e.alloc(0x160), e.alloc(0x160), e.alloc(0x160)
        e.poke(o + 0x0C, body); e.poke(o + 0x10, collision); e.poke(o + 0xA08, car); e.poke(car + 0xEC, o)
        for k in range(0x60, 0xE0, 4):
            e.poke(body + k, _flt(e, -10, 10))
        cars.append(car)
    for k, car in enumerate(cars):
        for c in range(0, 16, 4):
            e.poke(car + c, _flt(e, -1, 1))
        e.poke(car + 0xC8, e.rng.randrange(2), 1); e.poke(e.where['gCarList'] + 4 * k, car)
    e.poke(e.where['gNumCarsInRace'], len(cars))


@case('Powerup_CreateJunkInTrunk', 'if', False)
def _(e):
    _car, v = _powercar(e)
    _othercars(e, v); _o3dres(e, 0x1390)
    return [v, e.rng.choice((0, _flt(e, 0, 5)))]


@case('Powerup_ThrowGrenade', 'iiif', False, 2)
def _(e):
    car, v = _powercar(e)
    _othercars(e, v); _o3dres(e, 0x1391)
    links, player = e.alloc(0x60), e.alloc(16)
    e.poke(e.where['gGlobalsBuffer'], links); e.poke(links + 0x2C, e.rng.choice((0, 1, 1)))
    e.poke(car + 0xC6, e.rng.choice((0, 1, 1)), 1); e.poke(car + 0x158, player); e.poke(player, e.rng.randrange(2), 1)
    for k in range(32):
        e.poke(e.where['gInterestingEvent'] + 4 * k, e.rng.randrange(3))
    for k in range(2):
        e.poke(e.where['gInterestingEventCounter'] + 4 * k, e.rng.randrange(5))
    e.poke(e.where['gSimuTick'], e.rng.randrange(3))
    return [v, e.rng.choice((0, 2, 3, 7)), 0x1391, _flt(e, 0, 5)]


@case('VehicleEngineInit', 'iii', False)
def _(e):
    """An engine with a plausible torque curve, already converted or not."""
    engine, data, info = e.alloc(0x11C), e.alloc(0x80), e.alloc(12)
    e.poke(data, e.rng.choice((0, 1, 0x80, 0x81)), 1)
    e.poke(data + 4, e.rng.choice((word(6000.0), _flt(e, 1500, 9500))))
    e.poke(data + 0x14, _flt(e, 1, 200)); e.poke(data + 0x18, _flt(e, 1, 200))
    for k in range(5):
        e.poke(data + 0x20 + 4 * k, _flt(e, .5, 4))
    for k in range(16):
        e.poke(data + 0x34 + 4 * k, _flt(e, 50, 600))
    e.poke(info, data); e.poke(info + 4, _flt(e, .5, 2)); e.poke(info + 8, _flt(e, 0, 10))
    return [e.alloc(0xB10), engine, info]


@case('Vehicle_TestForTrickEvent', 'if', False)
def _(e):
    v = e.alloc(0xB10)
    e.poke(v + 0xADC, e.rng.randrange(48), 1)
    for off in (0xA1C, 0xA20, 0xA24):
        e.poke(v + off, e.rng.choice((_flt(e, -1, 1), _flt(e, -5, 5))))
    return [v, _flt(e, .3, 1.1)]


@case('Vehicle_InitBasicVehicleAssembly', 'ii', False)
def _(e):
    init = e.alloc(0xC0)
    e.infallible = True
    e.poke(init, e.rng.randrange(4)); e.poke(init + 4, e.alloc(0x90))
    for k in range(16):
        e.poke(init + 0x10 + 4 * k, _flt(e, -5, 5))
    glow, model = e.alloc(0x28), e.alloc(0x70)      # the resource, sometimes missing
    e.poke(glow, model); e.poke(model + 0x40, _flt(e, .2, 2)); e.poke(glow + 0x0C, 0)
    e.poke(glow + 0x1C, 0x6F336420); e.poke(glow + 0x20, e.rng.choice((0x1772, 0x1772, 1)))
    e.poke(e.where['gFirstResource'], glow)
    assembly = e.alloc(0x5E0)
    e.poke(assembly + 0x260 + 0x70, model)          # Object_Init, not written yet, would set it
    return [init, assembly]


@case('CarLevel2Assembly_Update', 'iif', False)
def _(e):
    v, a, data, exhaust = _vehicle(e), e.alloc(0x790), e.alloc(0x80), e.alloc(0x20)
    e.poke(v + 0x9D0, exhaust); e.poke(exhaust + 0x10, e.rng.randrange(4))
    e.poke(v + 0x7C, data); e.poke(data + 4, _flt(e, 4000, 9000))
    e.poke(v + 0x140, _flt(e, -1000, 11000))                # its speed,
    e.poke(v + 0x180, _flt(e, -20, 20)); e.poke(v + 0x184, _flt(e, 1, 10))     # and torque
    e.poke(e.where['gsTotalSimTime'], _flt(e, 0, 100)); e.poke(a + 0x708, _flt(e, 0, 7))
    for m in (a + 0x710, a + 0x750, int.from_bytes(e.mem[v + 0x0C:v + 0x10], 'little') + 0xA0):
        for k in range(16):
            e.poke(m + 4 * k, _flt(e, -2, 2))
    for off in (0x5E0, 0x670):
        e.poke(a + off + 0x70, e.rng.choice((0, 1, 1, 1)))      # only tested
    return [v, a, _flt(e, 0, .1)]


# UStream.c.  Addresses of the globals the map does not name are spelled out.

def _tag(s): return int.from_bytes(s.encode(), 'big')


def _packed(rng, size):
    """Data that Stream_DecompressChunk unpacks to exactly `size` bytes."""
    out, done = bytearray(), 0
    while done < size:
        left, kind = size - done, rng.randrange(4)
        n = min(left, rng.choice((3, 4, 9, 10, 17, 30, 31, 32, 60, 200, 264)))
        if kind == 0 or n < 3 or done < 0x40:       # literals
            n = min(left, rng.choice((1, 7, 40, 80)))
            code = 0x8800 | n
            out += code.to_bytes(2, 'big') + rng.randbytes(n)
        elif kind == 1:                             # fill
            n = min(n, 258)
            back = rng.randrange(1, 0x40)
            if not back & 7:
                back += 1
            code = 0x8800 | (back & 7) << 12 | (back & 0x38) << 5 | (n - 3)
            out += code.to_bytes(2, 'big')
        else:                                       # copy, forwards or reversed
            n = min(n, 265)
            c = min(n - 3, 7)
            if kind == 3:
                back = rng.randrange(1, min(done - 2, 0x7FF))
                if n > done - back + 2:             # would read before the buffer
                    n = min(n, 3); c = 0
            else:
                back = rng.randrange(1, min(done, 0x7FF))
            out += ((kind == 3) << 15 | c << 12 | back).to_bytes(2, 'big')
            if c == 7:
                out.append(n - 10)
        done += n
    return bytes(out)


def _stream(e, blocks=4):
    """One open stream file and `blocks` unattached blocks."""
    rng, w = e.rng, e.where
    e.infallible = True
    for n, size in (('gMusicStreamState', 1), ('gMovieAudioStreamState', 1),
                    ('gReadyMovieAudioChunksBeingFreed', 1), ('gReadyMusicChunksBeingFreed', 1),
                    ('gUrgentStreamWaiting', 1), ('gChannelHaveBeenReset', 1)):
        e.poke(w[n], rng.choice((0, 0, 1, 2, 3, 4)) if 'State' in n else rng.randrange(2), size)
    f = w['gStrmCB']
    e.mem[f:f + 0x1B0] = bytes(0x1B0)
    e.mem[f + 0x94:f + 0x9E] = b'DATA.TRK\0\0'
    for off, v, n in ((0x00, rng.choice((0, 1, 2, 3, -1)), 4), (0x04, rng.choice((0x6000, 0x12000)), 4),
                      (0x08, 0x6000 * rng.randrange(3), 4), (0x0C, rng.choice((-2, -1, 3)), 4),
                      (0x10, rng.choice((0, 0, 1)), 1), (0x11, rng.randrange(2), 1),
                      (0x12, rng.choice((-1, 0, 1, 2)), 2), (0x14, rng.randrange(9), 2),
                      (0x16, rng.choice((0xFFFF, 0, 9)), 2), (0x18, rng.getrandbits(9), 2),
                      (0x1A, rng.choice((-2, -1, 0, 1, 3)), 2), (0x1C, rng.randrange(3), 4),
                      (0x20, 0x100, 4), (0x24, 0x9000, 4), (0x28, rng.randrange(4), 4),
                      (0x30, rng.choice((0, 0, 1, 7, 8)), 2), (0x32, rng.randrange(8), 2),
                      (0xD4, rng.randrange(8), 1)):
        e.poke(f + off, v, n)
    res, toc = e.alloc(0x100), e.alloc(0x10 + 4 + 12 * 8) + 0x10
    e.mem[res:res + 0x100] = bytes(0x100)
    e.poke(toc - 4, res)
    e.poke(e.where['gAudMainInfo'] + 9, rng.randrange(2), 1)
    e.poke(toc, 8); e.poke(f + 0x2C, toc)
    for k in range(8):
        e.poke(f + 0x34 + 12 * k, rng.randrange(8), 2); e.poke(f + 0x36 + 12 * k, rng.randrange(2), 1)
        e.poke(toc + 4 + 12 * k, 0x6000 * k); e.poke(toc + 8 + 12 * k, 3)
    e.poke(w['gCurStreamFileIndex'], 0); e.poke(w['gNumOpenStreamFiles'], rng.randrange(3))
    e.poke(e.where['gGamePauser'], rng.choice((-1, 0)), 1); e.poke(e.where['gInFrontEnd'], rng.randrange(2), 1)
    e.poke(e.where['gGameStatus'], rng.choice((2, 4, 4, 4, 6)), 1)
    e.poke(e.where['gSimuTick'], rng.randrange(1000)); e.poke(e.where['gGameTick'], rng.randrange(1000))
    e.poke(w['gVideoAudioClipMask'], rng.choice((0, 0x40, 4, 0x0C, 0x30, rng.getrandbits(7))), 1)
    e.poke(w['gStreamStartupTimer'], rng.choice((0, 500))); e.poke(w['gLastAVClipLoaded'], rng.randrange(8))
    e.poke(w['gMusicPrimeCnt'], rng.randrange(3))
    for n in ('gReservedHead', 'gFilledBufHead', 'gFreeBufHead', 'gParseInfo', 'gDrive3DElemHead',
              'gCurrentReadBuf'):
        e.poke(w[n], 0)
    for n in ('gFreeListProducerHead', 'gFilledListConsumerHead', 'gFreeListConsumerHead',
              'gFilledListProducerHead', 'gCDBusy'):
        e.poke(w[n], 0, 1)
    pool = e.alloc(0x10)
    elems = e.alloc(8 * 32)
    for k in range(32):
        e.poke(elems + 8 * k, elems + 8 * k + 8 if k < 31 else 0)
    e.poke(pool + 0xA, 32, 2); e.poke(pool + 0xC, elems); e.poke(w['gDrive3DElemPool'], pool)
    out = []
    for _k in range(blocks):
        b = e.alloc(0x6040)
        for off, v in ((0, 0), (4, 0), (8, 0), (0xC, 0)):
            e.poke(b + off, v)
        out.append(b)
    return f, out


def _chunks(e, b):
    """Fill a block with whole chunks of every kind."""
    rng, a, end = e.rng, b + 0x40, b + 0x6040
    open_ = 0
    while end - a > 0x1000:
        kind = rng.choice(('SWVR', 'CTRL', 'VAGM', 'VAGB', 'MPG2', 'PADD', 'SHDR', 'SHDR', 'SHDR'))
        size = 4 * rng.randrange(0x20, 0x60)
        e.poke(a, _tag('SHOC' if kind == 'SHDR' else kind)); e.poke(a + 4, size)
        if kind[:3] == 'VAG':
            n = rng.randrange(4)
            e.poke(a + 0x14, n, 2); e.poke(a + 0x16, max(0, n - rng.randrange(2)), 2)
        elif kind == 'CTRL':
            e.poke(a + 0x14, 0x6000 * rng.randrange(9))
        elif kind == 'SHDR':
            total, l1 = rng.randrange(0x41, 0x700), 4 * rng.randrange(4)
            for off, v in ((0x10, _tag('SHDR')), (0x14, 0), (0x1C, 5), (0x20, total),
                           (0x18, _tag(rng.choice(('Csac', 'txf ', 'Cact', 'Cpyr', 'obf ')))),
                           (0x30, l1), (0x34, 8)):
                e.poke(a + off, v)
            a += size
            data = _packed(rng, total) if rng.randrange(2) else None
            raw = rng.randbytes(total) if data is None else total.to_bytes(4, 'little') + data
            size = (0x14 + len(raw) + 3) & ~3
            e.poke(a, _tag('SHOC')); e.poke(a + 4, size)
            e.poke(a + 0x10, _tag('SDAT' if data is None else 'Rdat'))
            e.mem[a + 0x14:a + 0x14 + len(raw)] = raw
        a += size
    e.poke(a, _tag('FILL')); e.poke(a + 4, end - a)


@case('Stream_DecompressChunk', 'iii', False)
def _(e):
    size = e.rng.randrange(0x41, 0x1000)
    data = _packed(e.rng, size)
    src, dst = e.alloc(len(data) + 32) + e.rng.randrange(2), e.alloc(size + 0x400) + e.rng.randrange(16)
    e.mem[src:src + len(data)] = data
    return [src, dst, size]


def _queues(e, fill):
    f, bs = _stream(e, 2 if fill else 4)
    w, rng = e.where, e.rng
    at = [rng.randrange(4), rng.randrange(4)]
    e.poke(w['gFreeListProducerHead'], at[0], 1); e.poke(w['gFreeListConsumerHead'], at[0], 1)
    e.poke(w['gFilledListConsumerHead'], at[1], 1)
    for n in ('gFreeList', 'gFilledList'):
        e.mem[w[n]:w[n] + 0x100] = bytes(0x100)
    e.poke(w['gCDBusy'], rng.randrange(2), 1)
    prev = {}
    for b in bs:
        _chunks(e, b) if fill else None
        q = rng.choice(('gFilledList', 'gFilledList', 'gFreeBufHead', 'gFilledBufHead'))
        if q == 'gFilledList':
            e.poke(w[q] + 4 * at[1], b); at[1] = (at[1] + 1) % 4
        else:
            e.poke(prev.get(q, w[q]), b); prev[q] = b
    e.poke(w['gFilledListProducerHead'], at[1], 1)
    return f, bs


@case('fillBuffers', 'i')
def _(e): _queues(e, False); return [e.rng.randrange(2)]


@case('SM_ParseBufs', ret=False)
def _(e):
    _queues(e, True)
    for n in ('pReadyMusicChunks', 'pReadyMovieAudioChunks', 'pFinishedChunks'):
        e.mem[e.where[n]:e.where[n] + 0x100] = bytes(0x100)
    for n in ('gReadyMusicTail', 'gReadyMusicHead', 'gReadyMovieAudioTail', 'gReadyMovieAudioHead',
              'gFinishedChunkTail', 'gFinishedChunkHead'):
        e.poke(e.where[n], e.rng.choice((0, 62)))
    return []


@case('loadStreamChunk', 'ii')
def _(e):
    c, rng = e.alloc(0x100), e.rng
    e.infallible = True
    e.poke(c + 0x18, _tag(rng.choice(('Csac', 'txf ', 'Cact', 'Cpyr', 'obf '))))
    e.poke(c + 0x20, rng.randrange(0x4000)); e.poke(c + 0x30, 4 * rng.randrange(8))
    e.poke(c + 0x34, rng.randrange(16))
    return [e.alloc(8), c]


@case('_readBufAsync', ret=False)
def _(e):
    _f, bs = _queues(e, False)
    if e.rng.randrange(4):
        at = e.where['gFreeListConsumerHead']
        e.poke(e.where['gFreeList'] + 4 * e.mem[at], bs[0])
    return []


@case('myAsyncReadCallback', 'ii', False)
def _(e):
    f, bs = _stream(e)
    rng, w = e.rng, e.where
    e.poke(w['gCurrentReadBuf'], bs[0])
    pos = int.from_bytes(e.mem[f + 8:f + 12], 'little')
    e.poke(bs[0] + 4, pos if rng.randrange(6) else 1)
    e.poke(bs[0] + 0x40, _tag(rng.choice(('SWVR', 'SHOC'))))
    if rng.randrange(2):
        e.poke(w['gFreeBufHead'], bs[1])
    e.poke(w['gFilledListProducerHead'], rng.randrange(4), 1)
    return [rng.choice((0x6000, 0x6000, 0x6000, 0x800)), rng.choice((0, 0, 0, 1))]


@case('Stream_OpenStreamFile', 'ii')
def _(e):
    f, bs = _stream(e)
    rng, w = e.rng, e.where
    e.mem[w['gFilledList']:w['gFilledList'] + 0x100] = bytes(0x100)
    bad = rng.choice((None, None, None, None, None, 'gFilledList', 'gFilledBufHead', 'gReservedHead', 'gCDBusy'))
    if bad:
        e.poke(w[bad], 1 if bad == 'gCDBusy' else bs[0], 1 if bad == 'gCDBusy' else 4)
    name = e.alloc(0x20)
    e.mem[name:name + 0x20] = b'TRACK01.TRK'.ljust(0x20, b'\0')
    return [name, rng.randrange(2)]


for _n, _s, _r in (('Stream_GetLoadingQuotient', '', True), ('Stream_StartPossiblePlayBack', '', False),
                   ('Stream_RequestPlayBack', 'iii', True), ('Stream_RequestUrgentPlayBack', 'ii', False),
                   ('Stream_RequestAmbientPlayBack', 'iii', True), ('Stream_StartMusic', 'i', False),
                   ('Stream_StartLoadingResource', 'ii', True), ('Stream_GetDataElement', 'i', True)):
    def _f(e, sig=_s, name=_n):
        _stream(e)
        for n in ('pReadyMusicChunks', 'pFinishedChunks'):
            e.mem[e.where[n]:e.where[n] + 0x100] = bytes(0x100)
        si = e.where['gStreamInfo']
        e.mem[si:si + 0x14] = bytes(0x14)
        if name == 'Stream_GetDataElement':
            if e.rng.randrange(2):
                q = e.alloc(8); e.poke(q, 0); e.poke(e.where['gDrive3DElemHead'], q)
            return [0]
        return [e.rng.randrange(8) if k == 0 else e.rng.randrange(2) for k in range(len(sig))]
    case(_n, _s, _r, 3)(_f)


@case('Stream_GetRandomStreamIndex', 'ii')
def _(e):
    rng = e.rng
    e.poke(e.where['gGlobalsBuffer'], e.alloc(0x40))
    e.poke(int.from_bytes(e.mem[e.where['gGlobalsBuffer']:e.where['gGlobalsBuffer'] + 4], 'little') + 0x34, rng.choice((0, 0, 1, 2, 3, -1)))
    e.poke(e.where['gNumCarsInRace'], rng.choice((0, 0, 0, 1))); e.poke(e.where['gSimuTick'], rng.randrange(200000))
    g = rng.randrange(77)
    a = e.where['gVoiceOverGroups'] + 12 * g
    e.poke(a, rng.randrange(50), 2); e.poke(a + 2, rng.choice((0, 1, 2, 5)), 2)
    e.poke(a + 4, rng.choice((-1, 0, 1)), 2); e.poke(a + 8, -10000)
    e.scramble('gRandTable2', 0x50); e.poke(e.where['gRandIndexk2'], rng.randrange(17))
    return [g, rng.randrange(20)]


# Files that are parsed in place or into VRAM

@case('TX_spParseTextureGroupFromStream', 'ii', more=2)
def _(e):
    e.infallible = True
    rng, body = e.rng, bytearray()
    word_ = lambda *v: b''.join((x & M32).to_bytes(4, 'little') for x in v)
    ids, lists, cluts = rng.randrange(4), [rng.randrange(4) for _ in range(rng.randrange(4))], rng.randrange(4)
    body += rng.randbytes(4 * ids)
    for n in lists:
        body += word_(0, 0, n)
        for _ in range(n):
            tex = bytearray(rng.randbytes(0x48))
            tex[0x31] = rng.randrange(1, 5)
            for j in range(4):
                tex[12 * j:12 * j + 4] = word_(4 * rng.randrange(0x20))
            body += tex
    entries = b''.join(word_(4 * rng.randrange(0x20)) + rng.randbytes(4) +
                       rng.choice((15, 16, 256)).to_bytes(2, 'little') + rng.randbytes(2) for _ in range(cluts))
    body += word_(0, len(entries)) + entries
    for _ in range(2):              # pixels, CLUT data
        n = 4 * rng.randrange(0x40)
        body += word_(0, n) + rng.randbytes(n)
    a = e.alloc(0x18 + len(body))
    e.poke(a + 0x10, rng.randrange(0x400, 0x2000), 2); e.poke(a + 0x12, sum(lists), 2)
    for o, v in ((0x14, cluts), (0x15, len(lists)), (0x16, ids)):
        e.poke(a + o, v, 1)
    e.mem[a + 0x18:a + 0x18 + len(body)] = body
    e.poke(e.where['TX_sboPatch_Texture_Discarding'], rng.randrange(2), 1)
    return [a, rng.randrange(2)]


@case('FO_spLoadFontFromStream', 'iii', more=2)
def _(e):
    n = e.rng.randrange(6)
    a, cluts = e.alloc(0x20 + 11 * n + 16 + 16 + 0x200), e.alloc(12)
    e.poke(a + 0x0A, n, 2); e.poke(a + 0x14, 0x20); e.poke(a + 0x1C, 0x20 + 11 * n)
    img = a + 0x20 + 11 * n
    e.poke(img + 4, e.rng.choice((1, 16, 31, 33)), 2); e.poke(img + 6, e.rng.choice((1, 8, 16, 23)), 2)
    return [a, cluts, e.rng.randrange(2)]


@case('PI_vSetToIPUTags', 'iii', False)
def _(e):
    return [e.alloc(0x100), e.w(), e.rng.choice((0, -1, 1, 0x1234, 0xFFFF0, 0xFFFF1, 0x2ABCDE))]


@case('PI_vPrepareLoadImageIntoVRAM', 'iiiiii', False)
def _(e):
    a = e.alloc(16)
    e.poke(a + 4, e.alloc(0x800)); e.poke(a + 12, e.alloc(0x2000))
    return [a, e.w(), e.rng.randrange(0x4000), e.rng.choice((16, 33, 64, 80)), e.rng.choice((16, 48, 63)),
            e.rng.choice((0, 1, 1, 2))]


@case('TrkInfo_ParseTrack', 'ii', more=2)
def _(e):
    e.infallible = True
    rng, parts = e.rng, []
    lights, glows, slices = rng.randrange(4), rng.randrange(1, 5), rng.randrange(4)
    anims, w, h, gw, gh = rng.randrange(4), rng.randrange(4), rng.randrange(4), rng.randrange(4), rng.randrange(3)

    def chunk(tag, size, *fields):
        b = bytearray(rng.randbytes(size))
        for o, v, n in ((0, _tag(tag), 4), (4, size, 4)) + fields:
            b[o:o + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, 'little')
        parts.append(b)

    index = lambda n: rng.choice((-1, rng.randrange(n)))
    trk = 0x20 + 0x40 * slices
    chunk('Trck', trk + 0x40 * anims, (0x10, slices, 1), (0x11, anims, 1),
          *((0x20 + 0x40 * k + o, rng.randrange(5), 1) for k in range(slices) for o in (0x39, 0x3A)),
          *((trk + 0x40 * k + 0x35, rng.choice((0xFF, 0, 1)), 1) for k in range(anims)),
          *((trk + 0x40 * k + 0x38, _flt(e, 1, 90), 4) for k in range(anims)))
    chunk('Curv', 0x40, (8, rng.randrange(1, 9), 4))
    chunk('GrIn', 0x50 + 4 * w * h, (0x10, w, 2), (0x12, h, 2),
          *((0x50 + 4 * k, rng.choice((-1, 4 * rng.randrange(99))), 4) for k in range(w * h)))
    for tag in ('GrVx', 'GrPi', 'GrFi', 'Visi', 'Junk'):
        chunk(tag, 0x20)
    chunk('Ligh', 0x10 + 0x20 * (lights + glows), (8, lights, 4), (12, glows, 4),
          *((0x10 + 0x20 * (lights + k) + 0x1C, index(glows), 4) for k in range(glows)))
    if rng.randrange(3):
        chunk('GrLi', 0x18 + 4 * gw * gh, (8, gw, 4), (12, gh, 4),
              *((0x18 + 4 * k, index(glows), 4) for k in range(gw * gh)))
    if rng.randrange(2):
        chunk('SunI', 0x40)
    rng.shuffle(parts)
    data = b''.join(parts)
    a = e.alloc(len(data))
    e.mem[a:a + len(data)] = data
    group, texs = e.alloc(0x20), e.alloc(0x48 * 4)
    e.poke(group + 2, 4, 2); e.poke(group + 0xC, texs)
    mgr, entries = e.alloc(12), e.alloc(16)
    e.poke(e.where['TG_sgspCurrentTextureGroupManager'], mgr)
    e.poke(mgr, entries); e.poke(entries + 8, group)
    return [a, len(data)]


# ---- running --------------------------------------------------------------

def run_side(mem, pc, args, sig, gp, eabi, hooks, ctx, cls=Machine):
    m = cls(bytearray(mem))
    m.hooks, m.ctx, m.eabi = hooks, ctx, eabi
    m.r = [0xDEAD0000 + k for k in range(32)]
    m.r[0], m.r[28], m.r[29], m.r[31] = 0, gp, STACK, STOP
    ni = nf = 0
    for k, (v, t) in enumerate(zip(args, sig)):
        if eabi:                    # target: ints $a0.., singles $f12, $f13, ..
            if t == 'f':
                m.f[12 + nf] = v & M32; nf += 1
            else:
                m.r[4 + ni] = v & M32; ni += 1
        elif k > 3:                 # clang, o32: by stack
            m.mem[STACK + 4 * k:STACK + 4 * k + 4] = struct.pack('<I', v & M32)
        elif t == 'f' and k < 2 and not sig[:k].strip('f'):
            m.f[12 + 2 * k] = v & M32   # clang, o32: $f12/$f14, then $a2/$a3
        else:
            m.r[4 + k] = v & M32
    m.run(pc)
    if m.r[29] != STACK:
        raise RuntimeError('stack pointer not restored')
    lo, hi = STACK - 0x10000, STACK + 64
    m.mem[lo:hi] = bytes(hi - lo)
    return m


def run_traced(mem, pc, args, sig, gp, hooks, ctx):
    """The original alone, raising autocase.Heal where it uses a bad address."""
    base = autocase.tracer(Machine)

    class Traced(base):
        def run(self, pc):
            ni = 0
            for k, t in enumerate(sig):
                if t != 'f':
                    self.src[4 + ni] = frozenset({(('arg', k), False)}); ni += 1
            super().run(pc)
    return run_side(mem, pc, args, sig, gp, True, hooks, ctx, Traced)


def first_diff(a, b, step=0x10000):
    for o in range(0, len(a), step):
        if a[o:o + step] != b[o:o + step]:
            return next(k for k in range(o, o + step) if a[k] != b[k])


_ctx = None
_files_o3d = []


def load_models(folder):
    """Real .o3d files, when there are any, join the random ones."""
    for path in sorted(glob.glob(os.path.join(folder, '*.o3d'))):
        if os.path.getsize(path) < 0x38000:
            _files_o3d.append(open(path, 'rb').read())


def _setup(ctx):
    global _ctx
    load_models(MODELS)
    funcs, externs, auto = ctx[1], *ctx[-2:]    # hooks hold closures, which cannot be pickled
    hooks = {a: (n.split('(')[0], kinds, autocase.result(rk)) for n, (a, kinds, rk) in auto.items()}
    for n, (kinds, fn) in EXTERNS.items():
        hooks[externs[n]] = (n, kinds, fn)
        if n in funcs:              # written since; still hooked, on both sides
            hooks[funcs[n]] = (n, kinds, fn)
    hooks[autocase.GENERIC] = ('unknown callback', '', pick(0))
    hooks[CALLBACK] = ('actor cmd', 'iiii', _actorcmd)
    hooks[DESTROY] = ('destroy', 'i', pick(0))
    hooks[LOOKUP] = ('texture lookup', 'iiiiiii', _texlookup)
    hooks[STARSEQ] = ('add stars', '', lambda ctx, m: _starseq(ctx, m, m.r[4]))
    hooks[BOLTSEQ] = ('add bolt', '', lambda ctx, m: _boltseq(ctx, m, m.r[4]))
    hooks[MOONSEQ] = ('add moon', '', lambda ctx, m: _moonseq(ctx, m, m.r[4]))
    hooks[STARINIT] = ('init stars', 'i', _starinit)
    hooks[ADDSEQ] = ('add sequence', '', lambda ctx, m: _addseq(ctx, m, m.r[4]))
    hooks[FILEDONE] = ('file done', 'ii', pick(0))
    _ctx = ctx[:-2] + (hooks,)


def reachable(prog, start, size):
    """Instructions control flow can reach, so dead code is not called a gap."""
    out, todo, end = set(), [start], start + size
    while todo:
        a = todo.pop()
        while start <= a < end and a not in out:
            out.add(a)
            i = prog.ins.get(a)
            mn = i.mnemonic if i else ''
            if mn in ('jr', 'j', 'b') or mn in BRANCHES:
                out.add(a + 4)                  # delay slot
                if i.target is not None and mn != 'jr':
                    todo.append(i.target)
                if mn in ('jr', 'j', 'b'):
                    break
                a += 8
            else:
                a += 4
    return out


UNTESTABLE = {
    'ParticleSystem_RenderRotating': 'calls SFXUtil_GifPacket_DefineTextureAndDrawMode with a 128-bit argument',
}


PARTS = 12      # tasks the trials of one function are dealt out to; a few take minutes in one


def check(task):
    """(function, part) -> (function, ok, report line, first failing trial, code executed).
    Deterministic: each trial is seeded by name and number."""
    name, part = task
    base, funcs, addrs, where, prog, trials, protos, hooks = _ctx
    why = 'not in src/' if name not in funcs else 'no address' if name not in addrs else None
    auto = name not in CASES
    if not why and auto:
        proto = protos.get(name)
        if not proto or 'L' in proto[1] or proto[0] == 'L':
            why = 'no prototype' if not proto else 'no test case: 64-bit argument or result'
        elif name in UNTESTABLE:
            why = UNTESTABLE[name]
    if why:
        return name, None, 'NOTEST %-36s %s' % (name, why), 0, set()
    fnames = {a: n for n, a in list(addrs.items()) + list(funcs.items())}
    start, seen = addrs[name], set()
    if auto:
        rk, kinds, _p = proto
        sig, ret, more = kinds.replace('d', 'f'), rk, .4
        make = None
    else:
        make, sig, ret, more = CASES[name]
    if name in EXTERNS:             # but run the function under test itself
        hooks = {a: h for a, h in hooks.items() if h[0] != name}
    ran = 0
    skipped = ''
    for t in range(part, int(trials * more), PARTS):
        e = Env(base, random.Random('%s/%d' % (name, t)), where)
        why = None
        if auto:
            def trace(mem, args, infallible):
                ctx = Ctx('%s/%d/ext' % (name, t), autocase.RETURNS, fnames)
                ctx.infallible = infallible
                m = run_traced(mem, start, args, sig, prog.gp, hooks, ctx)
                return m
            try:
                argv = autocase.make(proto, prog, start, (prog.funcs.get(start) or prog.analyze(start))['size'], trace)(e)
            except RuntimeError as err:
                skipped = str(err)
                continue
        else:
            argv = make(e)
        ran += 1
        try:
            sides = []
            for pc, eabi in ((start, True), (funcs[name], False)):
                ctx = Ctx('%s/%d/ext' % (name, t), e.fixed_top or e.top, fnames)
                ctx.sizes = e.sizes or ctx.sizes
                ctx.infallible = e.infallible
                sides.append(run_side(e.mem, pc, argv, sig, prog.gp, eabi, hooks, ctx))
            o, c = sides
        except RuntimeError as err:
            why = str(err)
        else:
            seen |= o.seen
            if o.log != c.log:
                k = next((k for k, (x, y) in enumerate(zip(o.log, c.log)) if x != y),
                         min(len(o.log), len(c.log)))
                why = 'call %d: %s, original %s' % (
                    k, c.log[k:k + 1] or 'none', o.log[k:k + 1] or 'none')
            elif ret == 'd' and o.f[0] != c.f[0]:
                why = 'returned single 0x%X, original 0x%X' % (c.f[0], o.f[0])
            elif ret and ret != 'd' and o.r[2] != c.r[2]:
                why = 'returned 0x%X, original 0x%X' % (c.r[2], o.r[2])
            elif o.mem != c.mem:
                why = 'memory differs at 0x%08X' % first_diff(o.mem, c.mem)
        if why:
            return name, False, 'FAIL   %-36s trial %d: %s' % (name, t, why), t, seen
    if not ran:
        return name, None, skipped and 'NOTEST %-36s the original cannot be run: %s' % (name, skipped), 0, seen
    return name, True, '', 0, seen


def merge(parts):
    """The results of one function's parts -> (ok, report line)"""
    name = parts[0][0]
    fails = [p for p in parts if p[1] is False]
    if fails:
        return False, min(fails, key=lambda p: p[3])[2]
    if not any(p[1] for p in parts):
        return None, next((p[2] for p in parts if p[2]), 'NOTEST %-36s no trials' % name)
    _base, _funcs, addrs, _where, prog, *_ = _ctx
    start, seen, auto = addrs[name], set().union(*(p[4] for p in parts)), name not in CASES
    size = (prog.funcs.get(start) or prog.analyze(start))['size']
    body = sorted(reachable(prog, start, size))
    miss = [a for a in body if a not in seen]
    return True, '%s %-36s %3d insns  cov %3d%%%s' % (
        'auto  ' if auto else 'equiv ', name, len(body), 100 * (len(body) - len(miss)) // len(body),
        '  unexecuted: ' + ' '.join('%X' % a for a in miss) if miss else '')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='*')
    ap.add_argument('--trials', type=int, default=60)
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument('--src', default=os.path.join(ROOT, 'src'))
    args = ap.parse_args()

    if not os.path.exists(CLANG):
        sys.exit('%s not found; set EQUIV_CLANG to a clang with the mipsel target' % CLANG)
    elf = Elf32(os.path.join(ROOT, 'orig', 'proto', 'SLUS_201.74'))
    prog = Program(elf)
    xmap = Xmap(os.path.join(ROOT, 'orig', 'proto', 'XMAP.TXT'))
    xmap.names(prog)                # gives prog.funcs the map's sizes
    addrs, where = xmap.function_addresses(), xmap.data_addresses()

    protos = autocase.prototypes(args.src, os.path.join(ROOT, 'include'))
    externs = {n: addrs[n] for n in EXTERNS}
    with tempfile.TemporaryDirectory() as tmp:
        funcs, blobs = build_units(tmp, sorted(glob.glob(os.path.join(args.src, '*.c'))),
                                   xmap, externs, addrs, protos)
    base = bytearray(MEMSIZE)
    for va, blob in elf.loadable():
        if va + len(blob) > HEAP:
            sys.exit('image overlaps the test heap')
        base[va:va + len(blob)] = blob
    for va, blob in blobs:
        base[va:va + len(blob)] = blob

    todo = args.names or sorted((set(funcs) | set(CASES)) - {'memcpy', 'memmove'})
    ctx = (base, funcs, addrs, where, prog, args.trials, protos, externs, AUTO)
    tasks = [(n, k) for k in range(PARTS) for n in todo]
    _setup(ctx)
    if args.jobs > 1:
        with ProcessPoolExecutor(args.jobs, initializer=_setup, initargs=(ctx,)) as ex:
            done = list(ex.map(check, tasks))
    else:
        done = [check(t) for t in tasks]
    parts = {}
    for d in done:
        parts.setdefault(d[0], []).append(d)
    results = [merge(parts[n]) for n in todo]
    bad = sum(ok is False for ok, _ in results)
    none = sum(ok is None for ok, _ in results)
    for ok, line in results:
        print(line)
    print('\n%d of %d behaviourally equivalent on random inputs, %d failed, %d not tested. '
          'NOT a byte-match result.' % (len(todo) - bad - none, len(todo), bad, none))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
