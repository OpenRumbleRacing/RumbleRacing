# Rumble Racing PS2 prototype — decompilation

Matching decompilation of the 2001-02-07 prototype (`orig/proto/SLUS_201.74`) against
the original executable. Sibling to `../rumble-racing-re`, which handles asset
formats rather than code.

## The target changed on 2026-12-24: read this first

`orig/proto/SLUS_201.74` (1,013,992 bytes, SHA-1 `a8801838291768c3f14e2c173aec9b9bf21615ab`)
replaced `SLES_501.20`, the 2001-03-27 build. **`orig/proto/XMAP.TXT` is this
executable's own link map**, so its addresses, names and sizes are exact, for
code and data alike. Checked:

- entry `0x100008`, `_gp` `0x1F98F0`, load size `0x156A80` and the heap at
  `0x256A80` are the same in both;
- 8,542 of 8,547 `jal`s land on the start of a function with a size in the map
  (the other five all call `0x1D0BE0`);
- 8,118 of 8,125 `$gp`-relative accesses fall inside a data symbol of the map.

Look names and addresses up in the map; no deltas, voting or placing by order.
The map was linked on 2001-02-07, so what this repo calls "the later build" is in
fact this one, *earlier* than `SLES_501.20`.

The tools, Makefile and README are converted. **The C was written against
`SLES_501.20`, the later build, then corrected**, so when a function differs, suspect
code that changed between the builds before register tricks. The old executable is at
`../rumble-racing-re/DATA-MAR/SLES_501.20`.

## Two versions, one source

`VERSION=proto` (default) or `VERSION=release` selects the image, symbols and object directory
(`tools/versions.py`). The release is the US one of 2001-03-21 (`orig/release/SLUS_201.74`, 979,560 bytes, SHA-1
`877be26612f103fb7b9a42ec9329753c3f23921b`, `_gp` `0x1F16F0`), built with the same compiler.

- The release compiles with `-d VERSION_RELEASE`, the prototype with no define. Write `#ifdef VERSION_RELEASE`.
- **A change is good only if both `make match` and `make match VERSION=release` keep every match they had.**
- Put structure differences in the headers. Give a function that was mostly rewritten two whole copies.
- The release has no link map. `make symbols VERSION=release` writes `config/release/symbols.txt` by comparison, so
  **its addresses are inferred, not exact**; the last column says how, and `?` means no call confirms it. If a
  function differs by one address, suspect the list first. Do not edit it: put a correction in
  `config/release/fixed.txt` (`address name (file.c)`) and run it again.
- `equiv` is only for the prototype. The release has the same VU0 micro code but different VU1 micro code
  (`src/LLVU1_A.dsm` has both, under `#ifdef`).
- A function that is only in the release needs a line in `fixed.txt`; so does the one behind a function that never
  returns (`MA_vMain`), because nothing else shows where that ends. One line per address.
- `tools/both.py` is the quick check of both versions; `tools/moves.py` tallies how field offsets move between
  paired functions, which finds a changed layout quickly.
- 137 prototype functions are not in the release: the debug console, the crash screen, the USB keyboard and some
  helpers. Only 244 bytes of the image's code have no name, all in start-up and library code: do not look for them.
- Everything below was learned on the prototype.

## Build configuration — all of this is derived, not guessed

| Fact | Value | Where it came from |
| --- | --- | --- |
| Compiler | `MW MIPS C Compiler (2.4.1.01)`, PlayStation2 | the image's own `.comment` section |
| | reports *Version 2.4 (Engineering Build 0017), Runtime Built: Dec 13 2000* | `mwccps2.exe -version` |
| Flags | `-O4,p -sdatathreshold 2048 -str readonly` | functions that match only at level 4, some with unchanged C (`Timing_InitModuleFunc`, `FO_vClearPacketLists`); was `-O3,p` until 2026-12-24; `make threshold` re-derives the 2048 |
| `$gp` | `0x001F98F0` (`0x001F6070` in `SLES_501.20`) | last word of `.reginfo`; `_gp` in the map |
| Language | pure C, no C++ | 108 `.c` files, zero mangled symbols in the map |
| Float args | consecutive `$f12`, `$f13`, `$f14` (EABI) | call sites loading two distinct constants |

Do not change these without evidence, and do not touch mwcc's
`-Cpp_exceptions` / `-RTTI` options — the game has no C++ in it.

## Workflow

```sh
make list                      # candidates, smallest first
make asm                       # regenerate asm/ for all named functions
make verify                    # asm/*.s vs the image, byte for byte
make symbols VERSION=release   # find the release functions; writes config/release/symbols.txt
make quick [FUNC=<Name>]       # match check in seconds, diffs for named functions; the working loop
make permute FUNC=<Name>       # reorder declarations for 45 s, keep the closest; run one at a time
make match [FUNC=<Name>]       # the full match check, the one to report
make equiv [FUNC=<Name>]       # behavioural check via clang; NOT a match check
make diff FUNC=<Name>          # compile its translation unit and diff
make vu                        # src/*.dsm (VU micro code) vs the image, byte for byte
make data                      # named tables and strings vs the image; `make match` does not check these
tools/addfuncs.py BATCH        # insert functions into src/ in link order
tools/gen_src.py               # refresh the STUB()/GLOBAL() entries for what is not written
```

`src/` is per **translation unit**, named from the link map (`UMisc.c`,
`LLInput.c`, …). `tools/diff.py` takes a *function* name and resolves the unit
from the map itself.

## Gotchas that have already cost time

- **Capstone rejects R5900 opcodes, and silently misreads others.** `sq` can
  come out as `ext`, `lq` as MSA, 3-operand `mult` as a DSP form. Never disassemble by handing a whole blob
  to capstone; use `tools/r5900.py`, which restarts after each failure and
  supplements 3-operand `mult`/`multu`, MMI (`0x1C`), `lq`/`sq`, and `padduw`.
  `lq`/`sq` appear in *every* mwcc stack frame, so a naive decoder rejects every
  non-leaf function.
- **`$gp` displacements will never match** between the target and a fresh
  object — your object doesn't contain the rest of the unit's globals, so the
  linker assigns different offsets. `tools/diff.py` symbolises both sides so
  this doesn't show as a false mismatch. Don't chase the immediate.
- **A diff off by exactly one address-materialisation instruction** (`lui %hi` +
  `addiu %lo` where the target has one `addiu ..., $gp, ...`) is the
  `-sdatathreshold` flag, or a struct whose size crossed 2048.
- **Struct sizes change codegen at every use site**, not just field offsets —
  both via the 2048 threshold and via strength-reduced index multiplies. In
  `Input_GetPadType` the whole function *is* a `* 0x2C` shift chain.
- **Delay slots.** Generated asm indents the delay-slot instruction by one
  space. When reading a target, remember the delay slot executes regardless of
  which way the branch went — that's often where an assignment lives.
- **The map's data sizes are excellent struct cross-checks.**
- **Invented names.** The map annotates objects
  `(object,global)` / `(object,local)`; `local` means file-`static`. Every type, field, macro
  and local name is ours; a field whose purpose is not known stays `unk_XX`.
- **No comments in `src/` and `include/`**, except one at the top of each file that says in ASD-STE100
  Simplified Technical English what the file does. `gen_src.py` and `addfuncs.py` write comments: remove them.

- **mwcc emits one `.text` section per function**, all with the same name. Find a
  function's code by its symbol's section number, never by section name.
- **`static` changes codegen.** mwcc knows which registers an already compiled
  static clobbers and keeps values in the others across the call. Mark every
  function the map calls `local` as `STATIC` (`types.h`), in link order. If a
  caller differs only in registers, write its callee first.
- **`u8` is the game's boolean**; a `daddiu $x, $zero, 1` in the target means one.
  Float-to-int is inline asm (`FloatToInt`), since a cast calls `fptosi`.
- **`lb` when a byte is copied or returned but `lbu` when it is tested** means a
  one-byte enum (`BYTE_ENUM` in `types.h`). A one-word struct is copied with `lwc1`.
- **Matching tricks that recur.** Declaration order mostly decides `$s0`, `$s1`, …;
  caching a global pointer in a local avoids reloads; `x > N-1` and `x >= N`
  compile differently; 16-byte copies are inline asm (`CopyQuad` in `types.h`).
- **VU0 code** is inline asm in `include/vu0.h`, where the argument order of each
  helper matters. mwcc will not expand an asm helper inside another inline.
- **Registers off with everything else right?** Try reading the pointer through a
  `static inline` getter, moving the floats of a callee's prototype before its
  integers, separate loop variables per loop, or the parameter as `void *self`.
- **More tricks for registers.** Shuffling the declarations at the top of a
  function, a few dozen orders at a time, often finds the match, so declare every
  local there and assign later. Use a pointer parameter itself as the moving
  pointer. Try sharing one loop variable between loops, or `n++` in the `for`
  header. An assignment's place relative to a call decides its delay slot. A size
  computed into a local first changes argument order.
- **Reloads.** `if (++x >= N)` reuses the value; `x++; if (x >= N)` reloads it. A
  global reloaded right after being written, or shared with a callback, is `volatile`.
- **Loop-invariant code** is not hoisted when assigned to a variable that has
  other uses (`q = p + 8;`). A constant kept in a local is loaded with `lui`/`ori`.
- **A nested inline can cost registers.** If a value computed by an inline inside
  another inline's arguments swaps registers with its neighbours, write it as a macro
  (`ColGlow_PackColor`). Reading one pointer chain through two getters, not a local,
  can fix a register too (`VM_GetCurrentIndex` / `VM_GetCurrentCamera`).
- **Constant order can depend on the rest of the unit.** Which inline-asm helpers
  are included reorders the constant loads in `Twister_Create`; `PI / 8.0f` and
  `0.3926991f` also differ.
- **`#pragma fast_fptosi on`** (front end) makes `(s32)f` a plain `cvt.w.s`/`mfc1`; code
  that goes through `$f8` still wants `FloatToInt`. `__abs` is an mwcc intrinsic.
- **`if/else` against `x = c ? a : b`**, and giving two locals one name, can each change the
  registers of a whole function. `Vec4 v = {...}` in a nested block places its copy.
- **Early returns.** mwcc stops filling delay slots from a branch target once a function
  has too many blocks, so `if (a || b) return;` and two separate `if`s can change every
  branch in it (`ParticleSystem_AddBurst`).
- **`base + i * size` with its operands swapped** is fixed by a small inline that returns
  the pointer (`ParticleSystem_At`); a swapped `or` by `x = a; x = x | b;`.
- **What the February build does differently**: options stop at their ends, no wrapping;
  no `gScrnY_ModScale` text scaling; no `car->team`; less random speech
  (`Stream_GetRandomStreamIndex`); effects are gated by `gCpuLoadMonitoring[0x13] < 0x55`,
  not a parameter; debug calls pass `"UFile.c", line`.
- **A wrong prototype costs instructions.** `s16`/`s8` parameters add sign extensions; a
  table read with `lb` is `s8`.
- **`addfuncs.py` drops text between functions** (a `#define`, say) and can put new declarations
  inside an `#ifdef`. Put macros in the file by hand; an unknown one compiles as a call.
- **Swapping operands** (`0.5f * (1.0f + dx)`), or the arms of a `?:`, can flip evaluation
  order or branch layout. If two pointers trade registers, move their declarations.
- **`STUB()` and `GLOBAL()` generate nothing**, on purpose (`types.h`): real empty bodies
  would change their callers. Replace a stub by writing the function (`addfuncs.py` does).
  A size added to an `extern x[]` can break matches too (`spVUPacketFormats_g`).
- **A pointer conversion in an argument** changes the order the arguments are evaluated in: passing a
  `Vec4 *` to a `void *` parameter is not the same as to a `Vec4 *` one. Check the prototype's
  type first when only that order is off (`stopwatch_Simulate`, `Twister_FindValidConnectingPoint`).
- **Extra float moves at the end of a calculation**, or its registers all shifted, can mean that it was
  an inline function: write one with its own locals (`Twister_GetSpeed`).
- **`#pragma inline_intrinsics on`** (then `reset`) makes `strcpy(dst, "literal")` a plain copy in place.
  `__memcpy` with a string literal crashes mwcc.
- **mwcc says nothing about a missing prototype** and passes floats as double (`lui 0x3ff0`), so the call is wrong.
- **`FE_Menus.c` is fragile**: a new struct member in a header it includes can swap constants in it. Reordering its
  `#include`s, or writing `- 40000` for `- 0x8000 - 0x1C40`, repaired that.
- **Order of evaluation**: arguments go right to left, so an asm helper with its parameters in another order fixes
  registers. `switch` tests its cases in reverse source order. Values written to both GS contexts are computed
  again for each: repeat the expression.
- **Loops**: `b` to the condition first means its bound is a global read there. Registers that trade places between
  loops want a variable per loop. Inline asm in a function turns strength reduction off.
- **`slti $at`** comes from `x <= N-1` or `x > N-1`, `slti $v0` from `x < N` or `x >= N`.
- **A sum recomputed at every use** comes from an `s32` assigned through a cast (`x0 = (s16)x;`), not from an `s16`.
- **`.p2align 3`** works in inline asm; the interrupt-disable loop needs it. An inline two levels deep that contains
  asm becomes a call: make the outer one a macro.
- **To find real mistakes in a mismatch**, compare both sides with the register names removed.
- **Older C was fitted to `-O3,p`.** At `-O4,p` try the plainest form first: assignments inside expressions (`x > (k = 0xFFFF)`),
  address macros and climbed declaration orders were often there only for level 3. `UHud.c` still
  has `#pragma optimization_level 3` around two functions, for `Hud_DrawPlayerSpecificStuff`.
- **Constants loaded in the wrong order** with all else right: the order carries over from earlier functions in the
  unit, so settle those first, in link order. A constant kept in a local, locals assigned in parameter order, or one
  prototype more (`umisc.h` in `FE_Menus.c`) have fixed it. What always worked in the end: from the first wrong call on, put a
  subset of that call's own float arguments in `f32` locals in a block around it, try all subsets (and orders of the computed
  ones), and keep a pool of different results, not only the best. Those blocks are fitted, not evidence of the original.
- **The size of the source text and the length of the checkout path** can change constant order in `FE_Menus.c` (rarely elsewhere).
  If one of its functions fails after an unrelated edit, add blank lines to test for this before you touch the C.
- **Functions the linker dropped** are named in `orig/proto/XMAP.TXT` and did influence their neighbours. Write one only if it
  makes another function match. `Hud_DrawLine` is the only one: its body is a guess, and nine functions of `UHud.c` need it.
- **Empty delay slots in the target**: one `x = c ? a : b` turned into `movn` sets off a clean-up pass over the whole
  function. Write it as `if/else`. `else { rest }` in place of an early return can do it too.
- **`if (!s)`** is folded away when an inline is passed `&local`; `if (s == NULL)` is not.
- **Registers in a large function**: tabulate the image's register against ours instead of counting words. Give unrelated
  uses their own locals, or reuse one long-lived local where the image shares a register, then try declaration orders.

- **Constants or arguments in the wrong order at one call, and no local helps**: the prototype may list its ints and floats
  in the wrong order. The registers are the same either way, the order of evaluation is not. `model` belongs after the
  floats in `FE_RenderInterfaceModel`; thousands of variants with locals had failed.
- **`x = c ? 1 : 0` for a flag used across a function**, or an early `return` in a loop, can change delay slots and alignment
  `nop`s everywhere: try `if/else` and `if (p) {...} else { return; }`.
- **Two long-lived integers that trade registers** while declaration order does nothing: a `(u32)` cast where one is passed
  (`FE_PrepareRace`), a loop variable reused for the answer, or a local declared again in the inner block.
- **`x` and `Fraction(x)` with swapped float registers**: pass the inline a pointer (`FractionAt(&x)`).
- **Print the register of each named value** for every variant instead of counting wrong words; it shows which declaration
  moves which register, and a few directed orders then do.
- **The output can depend on the length of the source path and the size of the environment** (`UHud.c`, `FE_Menus.c`). Before
  calling a file finished, run the match check from a folder with a much longer path and with a large environment variable.
- **A check that hangs with every object built** is waiting for a pipe that a leftover wine process holds: stop it, run again.

## State

Release, `make match VERSION=release`: 1,640 of 1,641. The other 137 prototype functions are not in that image. Left:
`Tumbler_CreateFragmentedActors` (`UTumbler.c`), 47 of 407 words, all of them `$sp` offsets. The image has frame `0x1c0` with
`model` at `0xbc`, `position` `0xb0`, `kind` `0xac`, `owner` `0xa8`, and `0xb4`/`0xb8` never touched; ours has frame `0x1b0` with
`0xac`, `0xa8`, `0xa4`, `0xa0`. mwcc gives spill slots from the top down, parameters in order, then locals, later ones
higher. So `position` has an 8-byte slot but is stored with `sw`. An `s64` parameter gives those very slots, with `sd` and extra
instructions; an unused copy of a parameter makes a 16-byte slot. About 6,000 variants failed (declaration orders, copies,
casts, constants in locals, parameter types, callee prototypes): do not search at random again, find a source form that
makes a pointer 8 bytes wide.

Prototype, `make match`: 1,745 of 1,745, every function of the game's own C (`Hud_DrawLine` is not in the image and not counted). `make vu`: both
micro code files, in both versions. `make data`: every table with a known address, in both versions. The raw-file path is `UStream.c` (blocks, chunks, decompression, queues),
then one `*_DownLoad*` / `*_Parse*` function per resource type.

`make match` is the only thing that shows a match; never report `make equiv` as one, and
it has not been run in full on this target. `tools/autocase.py` derives a test case from
the prototype; write one in `tools/equiv.py` when it reports `NOTEST` or low coverage.
mwcc-only inline asm needs a plain-C branch under `#ifdef __MWERKS__`, because equiv
builds with clang.

Compiling works because the `LMGR326B.DLL` beside `mwccps2.exe` is the stub from
`tools/lmstub/`, not because there is a licence. With the vendor DLL it needs a
valid `license.dat` or `LM_LICENSE_FILE`.
