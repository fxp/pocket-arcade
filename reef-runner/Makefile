M68K_PREFIX ?= $(shell if command -v m68k-elf-as >/dev/null; then echo m68k-elf-; else echo m68k-linux-gnu-; fi)
PYTHON ?= python3

ReefRunner.md: build/game.bin package.py
	$(PYTHON) package.py $< $@

build/game.bin: build/game.o
	$(M68K_PREFIX)ld -Ttext 0 -e 0x200 --oformat=binary -o $@ $<

build/game.o: game.s build/screens.inc
	$(M68K_PREFIX)as -m68000 --register-prefix-optional -o $@ $<

build/screens.inc: art.py ../starline-courier/art.py
	$(PYTHON) art.py

clean:
	rm -rf build ReefRunner.md

.PHONY: clean
