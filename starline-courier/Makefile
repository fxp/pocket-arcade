GBDK_HOME ?= /opt/gbdk
PYTHON ?= python3

StarlineCourier.gb: game.c art.h
	"$(GBDK_HOME)/bin/lcc" -Wm-ynSTARLINECOURIER -o $@ game.c

art.h: art.py
	$(PYTHON) art.py
