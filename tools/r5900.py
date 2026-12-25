"""R5900 (PS2 Emotion Engine) disassembly.

Capstone's MIPS backend stops dead on R5900-only opcodes -- about 23.8k of the
253k words in orig/proto/SLUS_201.74 -- so this module decodes word by word and
restarts after each failure, filling the gaps with a small supplemental
decoder for the encodings that actually show up in compiler output:

  mult/multu   opcode 0x00, funct 0x18/0x19, with a non-zero rd (3-operand)
  MMI          opcode 0x1C  (mult1, div1, madd, the p* SIMD ops, ...)
  lq / sq      opcode 0x1E / 0x1F  (every mwcc stack frame saves with these)
  padduw       MMI1 sa 0x18, used as the idiom for zeroing a register
  lqc2 / sqc2  opcode 0x36 / 0x3E, which capstone reads as Octeon bbit032/bbit132
  COP2         VU0 macro mode (vadd, vmulx, qmtc2, vcallms, ...)
  adda.s ...   the accumulator singles: adda, suba, mula, madd, msub, madda, msuba
  sqrt.s       takes its operand in ft here, in fs on every other MIPS
"""
import struct
from collections import namedtuple, Counter

from capstone import Cs, CS_ARCH_MIPS, CS_MODE_MIPS64, CS_MODE_LITTLE_ENDIAN
from capstone.mips import MIPS_OP_IMM

REGS = ['$zero', '$at', '$v0', '$v1', '$a0', '$a1', '$a2', '$a3',
        '$t0', '$t1', '$t2', '$t3', '$t4', '$t5', '$t6', '$t7',
        '$s0', '$s1', '$s2', '$s3', '$s4', '$s5', '$s6', '$s7',
        '$t8', '$t9', '$k0', '$k1', '$gp', '$sp', '$fp', '$ra']

MMI_FUNCT = {
    0x00: 'madd',  0x01: 'maddu', 0x10: 'mfhi1', 0x11: 'mthi1',
    0x12: 'mflo1', 0x13: 'mtlo1', 0x18: 'mult1', 0x19: 'multu1',
    0x1A: 'div1',  0x1B: 'divu1', 0x20: 'madd1', 0x21: 'maddu1',
    0x30: 'pmfhl', 0x31: 'pmthl', 0x34: 'psllh', 0x36: 'psrlh',
    0x37: 'psrah', 0x3C: 'psllw', 0x3E: 'psrlw', 0x3F: 'psraw',
}
MMI_CLASS = {0x08: 'mmi0', 0x09: 'mmi2', 0x28: 'mmi1', 0x29: 'mmi3'}
MMI1_SA   = {0x18: 'padduw'}
MMI_OTHER = {(0x08, 0x12): 'pextlw', (0x08, 0x16): 'pextlh', (0x08, 0x1A): 'pextlb',
             (0x28, 0x12): 'pextuw', (0x09, 0x0E): 'pcpyld', (0x29, 0x0E): 'pcpyud',
             (0x09, 0x12): 'pand', (0x09, 0x13): 'pxor', (0x29, 0x12): 'por',
             (0x29, 0x13): 'pnor', (0x08, 0x00): 'paddw', (0x08, 0x01): 'psubw',
             (0x08, 0x13): 'ppacw'}
FPU_ACC   = {0x04: 'sqrt.s', 0x18: 'adda.s', 0x19: 'suba.s', 0x1A: 'mula.s', 0x1C: 'madd.s',
             0x1D: 'msub.s', 0x1E: 'madda.s', 0x1F: 'msuba.s'}

# mnemonics that end a basic block by branching
BRANCHES = ('beq', 'bne', 'bgez', 'bgtz', 'blez', 'bltz', 'beql', 'bnel',
            'bgezl', 'bgtzl', 'blezl', 'bltzl', 'bc1t', 'bc1f', 'bc1tl',
            'bc1fl', 'beqz', 'bnez', 'bgezal', 'bltzal', 'b', 'bal')

VU_BC = ('vadd', 'vsub', 'vmadd', 'vmsub', 'vmax', 'vmini', 'vmul')
VU_OP = {0x1C: 'vmulq', 0x1D: 'vmaxi', 0x1E: 'vmuli', 0x1F: 'vminii', 0x20: 'vaddq',
         0x21: 'vmaddq', 0x22: 'vaddi', 0x23: 'vmaddi', 0x24: 'vsubq', 0x25: 'vmsubq',
         0x26: 'vsubi', 0x27: 'vmsubi', 0x28: 'vadd', 0x29: 'vmadd', 0x2A: 'vmul',
         0x2B: 'vmax', 0x2C: 'vsub', 0x2D: 'vmsub', 0x2E: 'vopmsub', 0x2F: 'vmini'}
VU_ACC = {0x1C: 'vmulaq', 0x1E: 'vmulai', 0x20: 'vaddaq', 0x21: 'vmaddaq', 0x22: 'vaddai',
          0x23: 'vmaddai', 0x24: 'vsubaq', 0x25: 'vmsubaq', 0x26: 'vsubai', 0x27: 'vmsubai',
          0x28: 'vadda', 0x29: 'vmadda', 0x2A: 'vmula', 0x2C: 'vsuba', 0x2D: 'vmsuba',
          0x2E: 'vopmula'}


def _vu0(w):
    """(mnemonic, operands) of a COP2 word, else None.  A VU operand's fields are
    written after it, as the assembler takes them: `vf11x`, not `vf11.x`."""
    rs, ft, fs, fd, fn = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 0x3F
    if not w >> 25 & 1:
        mn = {1: 'qmfc2', 2: 'cfc2', 5: 'qmtc2', 6: 'ctc2'}.get(rs)
        return mn and (mn, '%s, %s%d' % (REGS[ft], 'vf' if rs in (1, 5) else 'vi', fs))
    dest = ''.join(c for k, c in enumerate('xyzw') if w >> 24 - k & 1)
    dot = '.' + dest if dest else ''
    f = 'vf%d'.__mod__
    if fn < 0x1C:
        base = VU_BC[fn >> 2] if fn < 0x18 else 'vmul'
        return base + 'xyzw'[fn & 3] + dot, '%s, %s, %s%s' % (f(fd), f(fs), f(ft), 'xyzw'[fn & 3])
    if fn in VU_OP:
        third = {'q': 'Q', 'i': 'I'}.get(VU_OP[fn][-1] if fn < 0x28 else '', f(ft))
        return VU_OP[fn] + dot, '%s, %s, %s' % (f(fd), f(fs), third)
    if 0x30 <= fn <= 0x35:
        mn = {0x30: 'viadd', 0x31: 'visub', 0x32: 'viaddi', 0x34: 'viand', 0x35: 'vior'}.get(fn)
        return mn and (mn, 'vi%d, vi%d, %s' % ((ft, fs, (fd ^ 16) - 16) if fn == 0x32 else
                                               (fd, fs, 'vi%d' % ft)))
    if fn == 0x38:
        return 'vcallms', '%#x' % ((w >> 6 & 0x7FFF) * 8)
    if fn == 0x39:
        return 'vcallmsr', 'vi27'
    if fn < 0x3C:
        return None
    op = fd << 2 | fn & 3
    if op in range(0x00, 0x10) or op in range(0x18, 0x1C):
        base = ('vadda', 'vsuba', 'vmadda', 'vmsuba')[op >> 2] if op < 0x10 else 'vmula'
        return base + 'xyzw'[op & 3] + dot, 'ACC, %s, %s%s' % (f(fs), f(ft), 'xyzw'[op & 3])
    if op in VU_ACC:
        third = {'q': 'Q', 'i': 'I'}.get(VU_ACC[op][-1] if op < 0x28 else '', f(ft))
        return VU_ACC[op] + dot, 'ACC, %s, %s' % (f(fs), third)
    if 0x10 <= op < 0x18:
        return ('vitof%s' if op < 0x14 else 'vftoi%s') % (0, 4, 12, 15)[op & 3] + dot, \
            '%s, %s' % (f(ft), f(fs))
    fsf, ftf = 'xyzw'[w >> 21 & 3], 'xyzw'[w >> 23 & 3]
    return {0x1D: ('vabs' + dot, '%s, %s' % (f(ft), f(fs))),
            0x1F: ('vclipw.xyz', '%s, %sw' % (f(fs), f(ft))),
            0x2F: ('vnop', ''),
            0x30: ('vmove' + dot, '%s, %s' % (f(ft), f(fs))),
            0x31: ('vmr32' + dot, '%s, %s' % (f(ft), f(fs))),
            0x34: ('vlqi' + dot, '%s, (vi%d++)' % (f(ft), fs)),
            0x35: ('vsqi' + dot, '%s, (vi%d++)' % (f(fs), ft)),
            0x38: ('vdiv', 'Q, %s%s, %s%s' % (f(fs), fsf, f(ft), ftf)),
            0x39: ('vsqrt', 'Q, %s%s' % (f(ft), ftf)),
            0x3A: ('vrsqrt', 'Q, %s%s, %s%s' % (f(fs), fsf, f(ft), ftf)),
            0x3B: ('vwaitq', ''),
            0x3C: ('vmtir', 'vi%d, %s%s' % (ft, f(fs), fsf)),
            0x3D: ('vmfir' + dot, '%s, vi%d' % (f(ft), fs)),
            }.get(op)


Insn = namedtuple('Insn', 'addr word mnemonic ops target opaque')

_md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS64 | CS_MODE_LITTLE_ENDIAN)
_md.detail = True


def _supplement(addr, w):
    """Decode an R5900-only word capstone rejected, else None."""
    op = w >> 26
    rs, rt, rd, sa, fn = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 0x3F
    simm = struct.unpack('<h', struct.pack('<H', w & 0xFFFF))[0]
    if op == 0 and fn in (0x18, 0x19) and rd:
        mn = 'mult' if fn == 0x18 else 'multu'
        return Insn(addr, w, mn, '%s, %s, %s' % (REGS[rd], REGS[rs], REGS[rt]), None, False)
    if op == 0x1C:
        if fn == 0x04:
            return Insn(addr, w, 'plzcw', '%s, %s' % (REGS[rd], REGS[rs]), None, False)
        if fn in MMI_CLASS:
            mn = MMI1_SA.get(sa) if fn == 0x28 else None
            mn = mn or MMI_OTHER.get((fn, sa)) or MMI_CLASS[fn]
            return Insn(addr, w, mn, '%s, %s, %s' % (REGS[rd], REGS[rs], REGS[rt]), None, mn in MMI_CLASS.values())
        if fn in MMI_FUNCT:
            return Insn(addr, w, MMI_FUNCT[fn], '%s, %s, %s' % (REGS[rd], REGS[rs], REGS[rt]), None, False)
        return None
    if op == 0x11 and rs == 16 and fn in FPU_ACC:
        ops = '$f%d, $f%d' % ((sa, rt) if fn == 4 else (rd, rt))
        if fn in (0x1C, 0x1D):
            ops = '$f%d, ' % sa + ops
        return Insn(addr, w, FPU_ACC[fn], ops, None, False)
    if op == 0x12 and rs != 8:
        vu = _vu0(w)
        return vu and Insn(addr, w, vu[0], vu[1], None, False)
    if op in (0x36, 0x3E):
        mn = 'lqc2' if op == 0x36 else 'sqc2'
        return Insn(addr, w, mn, 'vf%d, %#x(%s)' % (rt, simm, REGS[rs]), None, False)
    if op in (0x1E, 0x1F):
        mn = 'lq' if op == 0x1E else 'sq'
        return Insn(addr, w, mn, '%s, %#x(%s)' % (REGS[rt], simm, REGS[rs]), None, False)
    return None


def _r5900_first(w):
    """True for words capstone *accepts* but gets wrong.

    Opcodes 0x1C/0x1E/0x1F are MMI/lq/sq here, but capstone reads them as
    SPECIAL2/MSA/SPECIAL3 (`sq $zero, 0($v1)` comes out as `ext $zero, ...`),
    and it reads the rd of a 3-operand mult/multu as a DSP accumulator.  These
    decode without an error, so waiting for a failure is not enough.
    """
    op = w >> 26
    return op in (0x1C, 0x1E, 0x1F, 0x36, 0x3E) or (op == 0x12 and w >> 21 & 31 != 8) or \
        (op == 0x11 and w >> 21 & 31 == 16 and w & 0x3F in FPU_ACC) or \
        (op == 0 and (w & 0x3F) in (0x18, 0x19) and (w >> 11) & 31 != 0)


def decode(blob, base):
    """Decode a blob into {addr: Insn}. Undecodable words are simply absent."""
    out, pos, n = {}, 0, len(blob) & ~3
    while pos < n:
        progressed = False
        for i in _md.disasm(blob[pos:], base + pos, 0):
            tgt = None
            for o in i.operands:
                if o.type == MIPS_OP_IMM:
                    tgt = o.imm
            w = struct.unpack_from('<I', blob, i.address - base)[0]
            if _r5900_first(w):
                break           # leave it to _supplement, then resume
            out[i.address] = Insn(i.address, w, i.mnemonic, i.op_str, tgt, False)
            pos = i.address - base + 4
            progressed = True
        if not progressed:
            w = struct.unpack_from('<I', blob, pos)[0]
            sup = _supplement(base + pos, w)
            if sup:
                out[base + pos] = sup
            pos += 4
    return out


class Program:
    """The decoded target image, plus discovered function boundaries."""

    def __init__(self, elf):
        self.elf = elf
        (self.base, blob), = [s for s in elf.loadable() if len(s[1]) > 0x1000]
        self.size = len(blob)
        self.blob = blob
        self.ins = decode(blob, self.base)
        self.gp = elf.gp_from_reginfo()
        self.callers = Counter()
        for i in self.ins.values():
            if i.mnemonic == 'jal' and i.target and self.contains(i.target):
                self.callers[i.target] += 1
        self.funcs = {}
        for s in sorted(self.callers):
            r = self.analyze(s)
            if r:
                self.funcs[s] = r

    def contains(self, addr):
        return self.base <= addr < self.base + self.size

    def word(self, addr):
        return struct.unpack_from('<I', self.blob, addr - self.base)[0]

    def analyze(self, start, limit=2048):
        """Walk from `start` to its `jr $ra`; None if the body isn't clean.

        A function ends at the first `jr $ra` that no forward branch jumps
        past.  Bodies containing a word we cannot decode are rejected outright
        rather than guessed at.
        """
        a, n, maxb = start, 0, start
        st = dict(calls=0, branches=0, loads=0, stores=0, fp=0,
                  opaque=0, frame=0, tail=0)
        while n < limit:
            i = self.ins.get(a)
            if i is None:
                return None
            if i.opaque:
                st['opaque'] += 1
            if i.mnemonic in ('jal', 'jalr'):
                st['calls'] += 1
            if i.mnemonic in ('lq', 'sq') and '($sp)' in i.ops:
                st['frame'] += 1
            if i.mnemonic.startswith('l') and '(' in i.ops:
                st['loads'] += 1
            if i.mnemonic.startswith('s') and '(' in i.ops and i.mnemonic != 'sq':
                st['stores'] += 1
            if i.mnemonic.startswith(('add.', 'sub.', 'mul.', 'div.', 'sqrt.',
                                      'cvt.', 'c.', 'mov.', 'neg.', 'abs.')) \
                    or i.mnemonic in ('mfc1', 'mtc1', 'lwc1', 'swc1'):
                st['fp'] += 1
            if i.mnemonic in BRANCHES or i.mnemonic == 'j':
                if i.target is not None and self.contains(i.target):
                    st['branches'] += 1
                    maxb = max(maxb, i.target)
                    if i.target < start:
                        st['tail'] += 1
                else:
                    st['tail'] += 1
            if i.mnemonic == 'jr':
                if i.ops.strip() == '$ra':
                    if maxb <= a:
                        st.update(start=start, end=a + 8, size=a + 8 - start, ninsn=n + 2)
                        return st
                else:
                    st['tail'] += 1
            a += 4
            n += 1
        return None
