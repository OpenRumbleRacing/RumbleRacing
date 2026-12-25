"""Minimal ELF32 little-endian reader.

Enough for both sides of this project: the stripped PS2 executable in orig/
(program headers only, no usable symtab) and the relocatable .o files that
mwccps2 emits (sections, symbols, relocations).
"""
import struct
from collections import namedtuple

Section = namedtuple('Section', 'name type flags addr offset size link info align entsize')
Symbol  = namedtuple('Symbol',  'name value size info shndx')
Reloc   = namedtuple('Reloc',   'offset sym type')
Segment = namedtuple('Segment', 'type offset vaddr filesz memsz flags')

# MIPS relocation types we care about.
R_MIPS_26      = 4
R_MIPS_HI16    = 5
R_MIPS_LO16    = 6
R_MIPS_GPREL16 = 7
R_MIPS_CALL16  = 11
RELOC_NAMES = {R_MIPS_26: '26', R_MIPS_HI16: 'hi', R_MIPS_LO16: 'lo',
               R_MIPS_GPREL16: 'gp_rel', R_MIPS_CALL16: 'call'}


class Elf32:
    def __init__(self, path):
        self.path = path
        self.data = open(path, 'rb').read()
        d = self.data
        if d[:4] != b'\x7fELF':
            raise ValueError('%s: not an ELF file' % path)
        self.entry, phoff, shoff = struct.unpack_from('<III', d, 24)
        phentsize, phnum = struct.unpack_from('<HH', d, 42)
        shentsize, shnum, shstrndx = struct.unpack_from('<HHH', d, 46)

        self.segments = []
        for i in range(phnum):
            t, off, va, _pa, fsz, msz, fl, _al = struct.unpack_from('<8I', d, phoff + i * phentsize)
            self.segments.append(Segment(t, off, va, fsz, msz, fl))

        raw = [struct.unpack_from('<10I', d, shoff + i * shentsize) for i in range(shnum)]
        strbase = raw[shstrndx][4] if shnum else 0

        def cstr(base, off):
            end = d.index(b'\0', base + off)
            return d[base + off:end].decode('latin-1')

        self.sections = [Section(cstr(strbase, r[0]), *r[1:]) for r in raw]
        self._by_name = {s.name: s for s in self.sections}

    def section(self, name):
        return self._by_name.get(name)

    def section_data(self, s):
        return self.data[s.offset:s.offset + s.size]

    def symbols(self):
        """Symbols from .symtab, or [] when the binary has none."""
        st = self.section('.symtab')
        strt = self.section('.strtab')
        if st is None or strt is None or st.size == 0:
            return []
        base = strt.offset
        out = []
        for o in range(st.offset, st.offset + st.size, 16):
            nm, val, sz, info, _other, shndx = struct.unpack_from('<IIIBBH', self.data, o)
            end = self.data.index(b'\0', base + nm)
            out.append(Symbol(self.data[base + nm:end].decode('latin-1'), val, sz, info, shndx))
        return out

    def relocs(self, section_name):
        """Relocations against `section_name`, as {byte offset: Reloc}."""
        return self._read_relocs(self.section('.rel' + section_name))

    def relocs_for(self, index):
        """Relocations against section number `index`.

        mwccps2 emits one `.text` per function, all with the same name, so
        code must be found by section number and never by name.
        """
        return self._read_relocs(next((s for s in self.sections
                                       if s.type == 9 and s.info == index), None))

    def _read_relocs(self, rs):
        if rs is None:
            return {}
        out = {}
        for o in range(rs.offset, rs.offset + rs.size, 8):
            off, info = struct.unpack_from('<II', self.data, o)
            out[off] = Reloc(off, info >> 8, info & 0xff)
        return out

    # ---- executable-image helpers -------------------------------------

    def loadable(self):
        """(vaddr, bytes) for each PT_LOAD segment that has file contents."""
        return [(s.vaddr, self.data[s.offset:s.offset + s.filesz])
                for s in self.segments if s.type == 1 and s.filesz]

    def word(self, addr):
        for va, blob in self.loadable():
            if va <= addr < va + len(blob) - 3:
                return struct.unpack_from('<I', blob, addr - va)[0]
        raise KeyError('0x%08X not in any loadable segment' % addr)

    def comment(self):
        s = self.section('.comment')
        return self.section_data(s) if s else b''

    def gp_from_reginfo(self):
        """PS2 images stash the final $gp in the last word of .reginfo."""
        s = self.section('.reginfo')
        if s is None or s.size < 24:
            return None
        return struct.unpack_from('<I', self.section_data(s), 20)[0]
