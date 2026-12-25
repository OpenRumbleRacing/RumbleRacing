# Rumble Racing (PS2 prototype, 2001-02-07) -- decompilation
#
# Run `make` for a summary of targets.

PYTHON ?= python3
CFLAGS ?= -O4,p -sdatathreshold 2048 -str readonly
FUNC   ?=

# proto (2001-02-07) or release (2001-03-21): see tools/versions.py
VERSION ?= proto
# a word selects the version too: `make progress prototype`, `make progress release`
WORDS := $(filter proto prototype release,$(MAKECMDGOALS))
ifneq ($(WORDS),)
ifneq ($(words $(WORDS)),1)
$(error give one version at a time, not: $(WORDS))
endif
VERSION := $(WORDS:prototype=proto)
endif
export VERSION

ORIG_proto   := orig/proto/SLUS_201.74 orig/proto/XMAP.TXT
ORIG_release := orig/release/SLUS_201.74 config/release/symbols.txt
ORIG  := $(or $(ORIG_$(VERSION)),$(error VERSION=$(VERSION): use proto or release))
TOOLS := tools/mwcps2-2.4-001213/mwccps2.exe

.PHONY: help symbols vu data format format-check quick permute asm list verify equiv diff match progress names threshold clean check-orig check-tools proto-only proto prototype release

help:
	@echo 'Targets:'
	@echo '  make list                     candidate functions to decompile, smallest first'
	@echo '  make asm                      regenerate asm/ for every named function'
	@echo '  make verify                   check asm/*.s byte-for-byte against the image'
	@echo '  make diff FUNC=<Name>         compile its translation unit and diff it'
	@echo '  make match [FUNC=<Name>]      byte-match src/ against the image, relocations applied'
	@echo '  make quick [FUNC=<Name>]      the same check, faster, with diffs for a named function'
	@echo '  make vu                       assemble the VU micro code and compare it with the image'
	@echo '  make data                     compare the named tables and strings of src/ with the image'
	@echo '  make format                   format src/ and include/ with .clang-format (format-check only looks)'
	@echo '  make permute FUNC=<Name>      reorder a function for 45 s, keep the closest version'
	@echo '  make progress prototype       run the match check and draw progress.svg / .png'
	@echo '  make progress release         the same for the release: progress-release.svg / .png'
	@echo '  make equiv [FUNC=<Name>]      behavioural check of src/ (clang + interpreter; not a match)'
	@echo '  make symbols VERSION=release  find the release functions by comparison with the prototype'
	@echo '  make names                    summary of the image and its link map'
	@echo '  make threshold                re-derive the -sdatathreshold value'
	@echo '  make clean                    remove build/ and asm/'
	@echo
	@echo 'VERSION=release, or the word release, selects the release for every target but equiv and threshold (now: $(VERSION))'
	@echo 'Compiler flags: $(CFLAGS)'

proto prototype release:
	@$(if $(filter-out proto prototype release,$(MAKECMDGOALS)),:,echo 'usage: make progress $@  (or another target)')

check-orig:
	@for f in $(ORIG); do test -f $$f || { \
	  echo "missing $$f -- see README.md, section \"What you need to supply\""; exit 1; }; done

proto-only:
	@test "$(VERSION)" = proto || { echo "this target is only for the prototype"; exit 1; }

check-tools:
	@test -f $(TOOLS) || { \
	  echo "missing $(TOOLS) -- see README.md, section \"What you need to supply\""; exit 1; }

list: check-orig
	@$(PYTHON) tools/export_asm.py --list

asm: check-orig
	@$(PYTHON) tools/export_asm.py --all

verify: check-orig
	@$(PYTHON) tools/verify_asm.py

equiv: proto-only check-orig
	@$(PYTHON) tools/equiv.py $(FUNC)

diff: check-orig check-tools
	@test -n "$(FUNC)" || { echo 'usage: make diff FUNC=Input_GetPadType'; exit 1; }
	@$(PYTHON) tools/diff.py $(FUNC) --flags "$(CFLAGS)"

match: check-orig check-tools
	@$(PYTHON) tools/match.py --flags "$(CFLAGS)" $(FUNC)

quick: check-orig check-tools
	@$(PYTHON) tools/quick.py $(FUNC)

CLANG_FORMAT ?= $(or $(shell command -v clang-format),$(lastword $(sort $(wildcard $(HOME)/.vscode/extensions/ms-vscode.cpptools*/LLVM/bin/clang-format))),clang-format)

format:
	@$(CLANG_FORMAT) -i src/*.c include/*.h

format-check:
	@$(CLANG_FORMAT) --dry-run -Werror src/*.c include/*.h && echo 'all files have the correct format'

vu: check-orig
	@$(PYTHON) tools/vu.py

data: check-orig check-tools
	@$(PYTHON) tools/data.py -v

permute: check-orig check-tools
	@test -n "$(FUNC)" || { echo 'usage: make permute FUNC=Camera_Init'; exit 1; }
	@$(PYTHON) tools/permute.py -b -t 45 $(FUNC)

progress: check-orig check-tools
	@$(PYTHON) tools/progress.py

symbols:
	@$(PYTHON) tools/findsyms.py -v

names: check-orig
	@$(PYTHON) tools/names.py

threshold: proto-only check-orig
	@$(PYTHON) tools/names.py --threshold

clean:
	rm -rf build asm
