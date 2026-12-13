CPPFLAGS += -D_DEFAULT_SOURCE -DMINIGB_APU_AUDIO_FORMAT_S16SYS
CFLAGS += -std=c11 -O2 -Wall -Wextra
core = gallery.c platform.c retro_player.c scores.c emulator.c library.c store.c vendor/minigb_apu/minigb_apu.c
headers = gallery.h gallery-games.h platform.h retro_player.h scores.h vendor/fceumm/libretro.h emulator.h library.h store.h font.h vendor/peanut_gb.h vendor/minigb_apu/minigb_apu.h
pocket-player: linux.c $(core) $(headers)
	$(CC) $(CPPFLAGS) $(CFLAGS) linux.c $(core) -o $@ $(LDFLAGS) -ldl
playtest: playtest.c $(core) $(headers)
	$(CC) $(CPPFLAGS) $(CFLAGS) playtest.c $(core) -o $@ $(LDFLAGS) -ldl

dock_dir = ../recovery/stock-kernel-dock
dock_assets = $(dock_dir)/PCHK/DockRescue
.PHONY: dock-panel usb-test-link
dock-panel: $(dock_dir)/dock_screen.c $(dock_dir)/expect.h linux.c $(core) $(headers)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $< $(core) -o $(dock_assets)/$@ $(LDFLAGS) -ldl
usb-test-link: $(dock_dir)/usb-test-link.c
	$(CC) $(CFLAGS) -pthread $< -o $(dock_assets)/$@ $(LDFLAGS)
