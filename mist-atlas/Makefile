GBDK_HOME ?= /opt/gbdk
PYTHON ?= python3
CHAPTERS := $(addprefix build/chapter,1 2 3 4 5 6 7 8 9)
FONTS := $(addprefix build/font,0 1 2)
OBJECTS := $(addsuffix .o,$(CHAPTERS) $(FONTS) build/art build/license)

MistAtlas.gb: game.c build/story.h build/art.h $(OBJECTS)
	"$(GBDK_HOME)/bin/lcc" -Wl-yt0x1B -Wm-ya1 -Wm-yo16 -Wm-ynMISTATLAS -o $@ game.c $(OBJECTS)

build/story.h: atlas_data.py story.txt unifont.hex.gz
	$(PYTHON) atlas_data.py

build/art.h: illustrate.py atlas_data.py ../starline-courier/art.py
	$(PYTHON) illustrate.py

$(addsuffix .c,$(CHAPTERS) $(FONTS)): build/story.h
build/art.c: build/art.h

build/license.c: FONT-LICENSE.txt
	@mkdir -p build
	$(PYTHON) -c "from pathlib import Path; import json; Path('$@').write_text('#pragma bank 15\nconst char font_license[] = '+json.dumps(Path('$<').read_text())+';\n')"

build/%.o: build/%.c
	"$(GBDK_HOME)/bin/lcc" -c -o $@ $<
