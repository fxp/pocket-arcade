CA65 ?= ca65
LD65 ?= ld65
PYTHON ?= python3

PrismCrossing.sfc: build/game.o lorom.cfg
	$(LD65) -C lorom.cfg -o $@ $<
	$(PYTHON) -c 'from pathlib import Path; import struct; p=Path("$@"); b=bytearray(p.read_bytes()); s=sum(b)&65535; struct.pack_into("<HH",b,0x7fdc,s^65535,s); p.write_bytes(b)'

build/game.o: game.s build/art.stamp
	$(CA65) -o $@ $<

build/art.stamp: art.py ../starline-courier/art.py
	$(PYTHON) art.py
	touch $@
