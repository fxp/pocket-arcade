CA65 ?= ca65
LD65 ?= ld65
PYTHON ?= python3

MoonbellCircuit.pce: build/game.o hucard.cfg
	$(LD65) -C hucard.cfg -o $@ $<

build/game.o: game.s build/art.stamp
	$(CA65) -o $@ $<

build/art.stamp: art.py ../starline-courier/art.py
	$(PYTHON) art.py
	touch $@
