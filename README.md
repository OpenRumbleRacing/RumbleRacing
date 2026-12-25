# Rumble Racing (PS2) decompilation

This repository contains C source code for two versions of the PlayStation 2 game Rumble Racing:
a prototype of 7 February 2001 and the US release of 21 March 2001. We made the source code from the game executables.
The aim is source code that compiles to the original machine code, byte for byte.

## Status

Prototype:

- All 1,745 functions in the C files of the game have source code, and all of them agree with the original machine code.
- The micro code for the two vector units (VU0 and VU1) also agrees with the original, byte for byte.

Release:

- All 1,641 functions in the C files of the game have source code, and all of them agree with the original machine code.
- The micro code for the two vector units also agrees with the original, byte for byte.
- 137 functions of the prototype are not in the release. Most of them are for the debug console, the crash screen and the USB keyboard.

The project compares each function with the original. It does not make a full game executable.

## What you need to supply

This repository does not contain the game or the compiler. Put these files in position before you start:

| Path | Item |
| --- | --- |
| `orig/proto/SLUS_201.74` | The prototype executable. Its SHA-1 value is `a8801838291768c3f14e2c173aec9b9bf21615ab`. |
| `orig/proto/XMAP.TXT` | The link map of the prototype executable. |
| `orig/release/SLUS_201.74` | The release executable, only for work on the release. Its SHA-1 value is `877be26612f103fb7b9a42ec9329753c3f23921b`. |
| `tools/mwcps2-2.4-001213/` | The Metrowerks CodeWarrior compiler for PS2, version 2.4. You must have a licence for it. |

Install `python3`, the Python package `capstone`, and `wine`.

## How to use the repository

1. To compare all the functions with the original, run `make match`.
2. To compare one function, run `make quick FUNC=<name>`.
3. To see the differences in one function, run `make diff FUNC=<name>`.
4. To write the original assembly code to `asm/`, run `make asm`.
5. To make sure that the assembly code is correct, run `make verify`.
6. To compare the micro code with the original, run `make vu`.
7. To compare the tables and strings with the original, run `make data`.
8. To give all C files the same format, run `make format`. The rules are in `.clang-format`. VS Code uses the same rules when you save a file.

These commands use the prototype. To use the release, add `VERSION=release` to the command, for example
`make match VERSION=release`.

To make a picture of the progress, run `make progress prototype` or `make progress release`.
The pictures are `progress.svg` and `progress-release.svg`.

`make match` does not count `Hud_DrawLine`, because this function is not in the executable.

## Bugs in the original game

Comments in the source show the known bugs of the original game. The code stays the same as the original.

- `BUG`: The release has this bug. The comment tells you if the prototype also has it.
- `FIXED BUG`: The prototype has this bug, and the release corrects it.
- `PROBABLE`: The behavior is in the code, but the effect or the intention is not fully known.

For a list of all the bugs, see [docs/BUGS.md](docs/BUGS.md). To see the comments, run `grep -rn -A5 "BUG (" src`.

## Directories

| Directory | Contents |
| --- | --- |
| `src/` | One source file for each source file of the original game. |
| `include/` | The header files. |
| `config/` | The symbol list of the release. |
| `tools/` | The scripts that compare, disassemble and examine the code. |
| `docs/` | Notes about the micro code, the passwords, the differences between the versions, the bugs, and the debug tools. |
| `orig/` | The original files. You supply them. |
| `asm/`, `build/` | Files that the tools make. |

## Two versions

The two versions use the same source files. Code that is only in the release is in `#ifdef VERSION_RELEASE`.
The release has no link map. The command `make symbols VERSION=release` compares the release with the prototype
and writes the addresses that it finds to `config/release/symbols.txt`.

If the tool cannot find an address, write the address in `config/release/fixed.txt`.

After each change to the source code, run `make match` for the two versions.

## Names

The names of the functions and global variables come from the link map of the prototype. They are the original names.
The release has some functions and variables that are not in the prototype. We selected those names.
The link map does not give the names of types, structure fields, macros and local variables.
We selected those names from the function of each item in the code. A field with the name `unk_XX` has an unknown function.

## Limits

- The same machine code can come from different source code. Thus the original source code was possibly different.
- Some code has an unusual form, because only that form gives the same machine code.
- The body of `Hud_DrawLine` is an estimate. The link map gives only its name.

For the compiler settings and technical notes, refer to `CLAUDE.md`.
