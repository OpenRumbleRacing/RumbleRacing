#!/bin/sh
# Run the Metrowerks PS2 compiler under wine.
#
# The toolchain is four Win32 x86 binaries, so this needs wine (plus Rosetta on
# Apple Silicon).  Expect it to be slow -- x86 emulation of a 2000-vintage
# compiler is not fast.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
MW="$ROOT/tools/mwcps2-2.4-001213"

[ -x "$MW/mwccps2.exe" ] || { echo "mwcc.sh: $MW/mwccps2.exe not found." >&2
  echo "  The compiler is deliberately gitignored. See README.md." >&2; exit 1; }
command -v wine >/dev/null || { echo "mwcc.sh: wine not found on PATH." >&2; exit 1; }

export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-mwcps2}"
export WINEDEBUG="${WINEDEBUG:--all}"
# A real compile needs a FLEXlm licence for feature Win32_Plugins_MIPS_PS2:
# either license.dat next to mwccps2.exe, or LM_LICENSE_FILE (a Windows-style
# path, e.g. 'Z:\\path\\to\\license.dat'), which wine passes through.
export MVK_CONFIG_LOG_LEVEL=0
# Silences a usage warning; we never include system headers.
export MWCIncludes=include

# Run headless.  This is not cosmetic and it is not optional for batch use:
# when the FLEXlm licence check in LMGR326B.DLL fails, mwccps2 reports it by
# calling MessageBoxA and then parks in GetMessageW waiting for a button click
# that no script will ever supply -- the process burns ~0.7s of CPU and then
# idles at 0% forever.  With no graphics driver loaded the dialog cannot be
# created, so the same failure returns at once and prints its reason on stderr.
# As a bonus this also drops the MoltenVK/Vulkan banner the mac driver emits.
DRV="winemac.drv=d;winex11.drv=d;winewayland.drv=d"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:+$WINEDLLOVERRIDES;}$DRV"

# A small, fixed environment: its size can change the order in which the compiler loads constants.
exec env -i HOME="$HOME" PATH="$PATH" ${TMPDIR:+TMPDIR="$TMPDIR"} ${LM_LICENSE_FILE:+LM_LICENSE_FILE="$LM_LICENSE_FILE"} \
  WINEPREFIX="$WINEPREFIX" WINEDEBUG="$WINEDEBUG" WINEDLLOVERRIDES="$WINEDLLOVERRIDES" \
  MVK_CONFIG_LOG_LEVEL=0 MWCIncludes="$MWCIncludes" \
  wine "$MW/mwccps2.exe" "$@" </dev/null
