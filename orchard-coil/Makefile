GBDK_HOME ?= /opt/gbdk
PYTHON ?= python3

OrchardCoil.gb: game.c art.h Makefile
	"$(GBDK_HOME)/bin/lcc" -Wm-ynORCHARDCOIL -o $@ game.c

art.h: art.py ../starline-courier/art.py
	$(PYTHON) art.py
