GBDK_HOME ?= /opt/gbdk
KIT := ../pocket-kit

$(ROM).gb: game.c $(KIT)/ui.h art.h
	"$(GBDK_HOME)/bin/lcc" -I. -I$(KIT) -Wm-yn$(TITLE) -o $@ game.c

art.h: $(KIT)/tiles.py ../starline-courier/art.py
	python3 $(KIT)/tiles.py $(ROM) $@
