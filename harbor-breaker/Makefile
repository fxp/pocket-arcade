CA65 ?= ca65
LD65 ?= ld65

HarborBreaker.nes: build/game.o nrom.cfg
	$(LD65) -C nrom.cfg -Ln build/labels.txt -o $@ $<

build/game.o: game.s build/tiles.inc
	$(CA65) -g -o $@ $<

build/tiles.inc: art.py ../starline-courier/art.py
	python3 art.py
