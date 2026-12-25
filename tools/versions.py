"""The versions of the game this source is for, and where the files of each one are.

The environment variable VERSION selects one (`make match VERSION=release`); without it, `proto`.
Source code tests VERSION_RELEASE; the prototype is built without any define.
"""
import os
import sys
from collections import namedtuple

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
Version = namedtuple('Version', 'name title sha1 symbols defines')
VERSIONS = {v.name: v for v in (
    # The link map of the prototype is its own: every name, address and size is exact.
    Version('proto', 'US prototype, 2001-02-07', 'a8801838291768c3f14e2c173aec9b9bf21615ab',
            os.path.join('orig', 'proto', 'XMAP.TXT'), ()),
    # No map exists for the release.  tools/findsyms.py writes this one by comparison.
    Version('release', 'US release, 2001-03-21', '877be26612f103fb7b9a42ec9329753c3f23921b',
            os.path.join('config', 'release', 'symbols.txt'), ('VERSION_RELEASE',)),
)}


def paths(version):
    """-> (executable, symbol map, object directory)"""
    return (os.path.join(ROOT, 'orig', version.name, 'SLUS_201.74'), os.path.join(ROOT, version.symbols),
            os.path.join(ROOT, 'build', version.name))


_name = os.environ.get('VERSION') or 'proto'
if _name not in VERSIONS:
    sys.exit('VERSION=%s: use one of %s' % (_name, ', '.join(VERSIONS)))
CURRENT = VERSIONS[_name]
ELF, SYMBOLS, BUILD = paths(CURRENT)
DEFINES = [x for d in CURRENT.defines for x in ('-d', d)]
