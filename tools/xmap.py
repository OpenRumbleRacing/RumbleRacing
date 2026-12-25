"""Names, addresses and sizes from orig/proto/XMAP.TXT, the Metrowerks link map.

The map is the prototype's own (its .symtab is empty), so everything in it is
exact: code and data, with the source file each symbol came from.  The list for
the release, config/release/symbols.txt, has the same rows but is inferred.
"""
import re
from bisect import bisect_right
from collections import defaultdict, namedtuple

ROW_RE = re.compile(r'^\s+([0-9A-F]{8}) ([0-9A-F]{8}) \.?(text|sbss|sdata|bss|data|rodata|COMMON|vutext)'
                    r'\s+(\S+)\s+\((.+)\)\s*$')
TREE_RE = re.compile(r'^\s*\d+\]\s+(\S+) \((\w+),(\w+)\) found in (.+?)\s*$')

TextSym = namedtuple('TextSym', 'addr size name file')
DataSym = namedtuple('DataSym', 'addr size name file section')


class Xmap:
    def __init__(self, path):
        self.text = []
        self.data = []
        self.scope = {}          # name -> 'global' | 'local'
        for line in open(path, errors='replace'):
            m = ROW_RE.match(line.split('\t;')[0])
            if m:
                a, z, sec, name, f = int(m[1], 16), int(m[2], 16), m[3], m[4], m[5].strip()
                if name.startswith('.') or sec == 'vutext' and '$' in name:
                    continue                        # the section itself
                if sec == 'text':
                    self.text.append(TextSym(a, z, name, f))
                else:
                    self.data.append(DataSym(a, z, name, f, sec))
                continue
            m = TREE_RE.match(line)
            if m:
                self.scope.setdefault(m.group(1), m.group(3))

        self.by_file = defaultdict(list)
        for s in self.text:
            self.by_file[s.file].append(s)
        self.data_by_name = {s.name: s for s in self.data}
        self._sorted = sorted((s for s in self.data if s.size), key=lambda s: s.addr)
        self._starts = [s.addr for s in self._sorted]

    def functions(self):
        """{address: (size, name, file)} for everything in .text with a size."""
        return {s.addr: (s.size, s.name, s.file) for s in self.text if s.size}

    def game_functions(self):
        """The same without libraries and start-up code."""
        return {a: v for a, v in self.functions().items()
                if v[2].endswith('.c') and v[2] != 'gcc_wrapper.c'}

    def names(self, prog):
        """{address: (name, file)}, and give prog.funcs the map's extents."""
        out = {}
        for a, (z, n, f) in self.functions().items():
            st = prog.funcs.get(a) or prog.analyze(a) or \
                dict(calls=0, branches=0, loads=0, stores=0, fp=0, opaque=1, frame=0, tail=1)
            prog.funcs[a] = dict(st, size=z, end=a + z, ninsn=z // 4)
            out[a] = (n, f)
        return out

    def addresses(self, unit=None):
        """{name: address} of code and data.  Where files share a name, `unit`'s
        own wins.  Literals (`@123`) are left out: their numbers mean nothing."""
        out = {}
        for s in sorted(self.text + self.data, key=lambda s: (s.file != unit, not s.size)):
            if s.name[0] not in '@$':       # a static in a function is `name$1234`
                out.setdefault(s.name.split('$')[0], s.addr)
        return out

    def data_addresses(self, unit=None):
        """The same for data alone."""
        code = {s.name for s in self.text}
        return {n: a for n, a in self.addresses(unit).items() if n not in code}

    def function_addresses(self):
        """{name: address} of code; the game's own wins over a library's."""
        out = {n: a for a, (_z, n, _f) in self.functions().items()}
        out.update((n, a) for a, (_z, n, _f) in self.game_functions().items())
        return out

    def find(self, addr):
        """The data symbol that `addr` lies in, or None."""
        i = bisect_right(self._starts, addr) - 1
        if i >= 0 and addr < self._starts[i] + self._sorted[i].size:
            return self._sorted[i]
        return None

    def label(self, addr):
        """`symbol+offset` for a data address, or None."""
        s = self.find(addr)
        return s and s.name + ('+%#x' % (addr - s.addr) if addr != s.addr else '')

    def is_static(self, name):
        """True when the map's call tree marks the symbol file-local."""
        return self.scope.get(name) == 'local'

    # ---- small-data threshold ----------------------------------------

    def sdata_threshold_bracket(self, game_only=True):
        """(largest object in small data, smallest in large data).

        Restrict to the game's own .c files: the prebuilt libraries were
        compiled with a much lower default and put even 4-byte objects in
        .data, which makes a whole-map bracket come out self-contradictory.
        """
        def keep(s):
            return not game_only or (s.file.endswith('.c') and '.a ' not in s.file)
        small = [s for s in self.data if s.section in ('sdata', 'sbss') and s.size and keep(s)]
        large = [s for s in self.data if s.section in ('bss', 'data') and s.size and keep(s)]
        return max(small, key=lambda s: s.size), min(large, key=lambda s: s.size)
