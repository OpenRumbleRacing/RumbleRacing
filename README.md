# Rumble Racing (PS2 prototype) decompilation

This repository contains C source code for a prototype of the PlayStation 2 game Rumble Racing.
The date of the prototype is 7 February 2001. We made the source code from the game executable.
The aim is source code that compiles to the original machine code, byte for byte.

## Status

- All 1,745 functions in the C files of the game have source code, and all of them agree with the original machine code.
- The micro code for the two vector units (VU0 and VU1) also agrees with the original, byte for byte.
- The project compares each function with the original. It does not make a full game executable.

## What you need to supply

This repository does not contain the game or the compiler. Put these files in position before you start:

| Path | Item |
| --- | --- |
| `orig/SLUS_201.74` | The prototype executable. Its SHA-1 value is `a8801838291768c3f14e2c173aec9b9bf21615ab`. |
| `orig/XMAP.TXT` | The link map of the executable. |
| `tools/mwcps2-2.4-001213/` | The Metrowerks CodeWarrior compiler for PS2, version 2.4. You must have a licence for it. |

Install `python3`, the Python package `capstone`, and `wine`.

## How to use the repository

1. To compare all the functions with the original, run `make match`.
2. To compare one function, run `make quick FUNC=<name>`.
3. To see the differences in one function, run `make diff FUNC=<name>`.
4. To write the original assembly code to `asm/`, run `make asm`.
5. To make sure that the assembly code is correct, run `make verify`.
6. To compare the micro code with the original, run `make vu`.

`make match` does not count `Hud_DrawLine`, because this function is not in the executable.

## Directories

| Directory | Contents |
| --- | --- |
| `src/` | One source file for each source file of the original game. |
| `include/` | The header files. |
| `tools/` | The scripts that compare, disassemble and examine the code. |
| `docs/` | Notes about the micro code. |
| `orig/` | The original files. You supply them. |
| `asm/`, `build/` | Files that the tools make. |

## Names

The names of the functions and global variables come from the link map. They are the original names.
The link map does not give the names of types, structure fields, macros and local variables.
We selected those names from the function of each item in the code. A field with the name `unk_XX` has an unknown function.

## Limits

- The same machine code can come from different source code. Thus the original source code was possibly different.
- Some code has an unusual form, because only that form gives the same machine code.
- The body of `Hud_DrawLine` is an estimate. The link map gives only its name.

For the compiler settings and technical notes, refer to `CLAUDE.md`.
