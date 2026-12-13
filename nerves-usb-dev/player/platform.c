#include "platform.h"
#include <string.h>
#include <strings.h>

const struct game_platform platforms[PLATFORM_COUNT] = {
    [GB] = {"GB", ".gb", "GAME BOY", NULL, NULL},
    [FC] = {"FC", ".nes", "FAMICOM", "/usr/local/lib/fceumm_libretro.so", "POCKET_NES_CORE"},
    [SFC] = {"SFC", ".sfc", "SUPER FAMICOM", "/usr/local/lib/snes9x2010_libretro.so", "POCKET_SFC_CORE"},
    [MD] = {"MD", ".md", "MEGA DRIVE", "/usr/local/lib/genesis_plus_gx_libretro.so", "POCKET_MD_CORE"},
    [GBA] = {"GBA", ".gba", "GAME BOY ADVANCE", "/usr/local/lib/mgba_libretro.so", "POCKET_GBA_CORE"},
    [PCE] = {"PCE", ".pce", "PC ENGINE", "/usr/local/lib/mednafen_pce_fast_libretro.so", "POCKET_PCE_CORE"}
};

enum platform_id platform_for(const char *name) {
    const char *ext = strrchr(name, '.');
    if (ext) {
        for (unsigned i = 0; i < PLATFORM_COUNT; ++i)
            if (!strcasecmp(ext, platforms[i].extension)) return (enum platform_id)i;
    }
    return PLATFORM_COUNT;
}
