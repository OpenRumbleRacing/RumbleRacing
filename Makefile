# Rumble Racing (PS2 prototype, 2001-02-07) -- decompilation
#
# Run `make` for a summary of targets.

PYTHON ?= python3
CFLAGS ?= -O4,p -sdatathreshold 2048 -str readonly
FUNC   ?=

ORIG  := orig/SLUS_201.74 orig/XMAP.TXT
TOOLS := tools/mwcps2-2.4-001213/mwccps2.exe

.PHONY: help vu quick permute asm list verify equiv diff match progress names threshold clean check-orig check-tools

help:
	@echo 'Targets:'
	@echo '  make list                     candidate functions to decompile, smallest first'
	@echo '  make asm                      regenerate asm/ for every named function'
	@echo '  make verify                   check asm/*.s byte-for-byte against the image'
	@echo '  make diff FUNC=<Name>         compile its translation unit and diff it'
	@echo '  make match [FUNC=<Name>]      byte-match src/ against the image, relocations applied'
	@echo '  make quick [FUNC=<Name>]      the same check, faster, with diffs for a named function'
	@echo '  make vu                       assemble the VU micro code and compare it with the image'
	@echo '  make permute FUNC=<Name>      reorder a function for 45 s, keep the closest version'
	@echo '  make progress                 run the match check and draw progress.svg / .png'
	@echo '  make equiv [FUNC=<Name>]      behavioural check of src/ (clang + interpreter; not a match)'
	@echo '  make names                    summary of the image and its link map'
	@echo '  make threshold                re-derive the -sdatathreshold value'
	@echo '  make clean                    remove build/ and asm/'
	@echo
	@echo 'Compiler flags: $(CFLAGS)'

check-orig:
	@for f in $(ORIG); do test -f $$f || { \
	  echo "missing $$f -- see README.md, section \"What you need to supply\""; exit 1; }; done

check-tools:
	@test -f $(TOOLS) || { \
	  echo "missing $(TOOLS) -- see README.md, section \"What you need to supply\""; exit 1; }

list: check-orig
	@$(PYTHON) tools/export_asm.py --list

asm: check-orig
	@$(PYTHON) tools/export_asm.py --all

verify: check-orig
	@$(PYTHON) tools/verify_asm.py

equiv: check-orig
	@$(PYTHON) tools/equiv.py $(FUNC)

diff: check-orig check-tools
	@test -n "$(FUNC)" || { echo 'usage: make diff FUNC=Input_GetPadType'; exit 1; }
	@$(PYTHON) tools/diff.py $(FUNC) --flags "$(CFLAGS)"

match: check-orig check-tools
	@$(PYTHON) tools/match.py --flags "$(CFLAGS)" $(FUNC)

quick: check-orig check-tools
	@$(PYTHON) tools/quick.py $(FUNC)

vu: check-orig
	@$(PYTHON) tools/vu.py

permute: check-orig check-tools
	@test -n "$(FUNC)" || { echo 'usage: make permute FUNC=Camera_Init'; exit 1; }
	@$(PYTHON) tools/permute.py -b -t 45 $(FUNC)

progress: check-orig check-tools
	@$(PYTHON) tools/progress.py

names: check-orig
	@$(PYTHON) tools/names.py

threshold: check-orig
	@$(PYTHON) tools/names.py --threshold

clean:
	rm -rf build asm
