#pragma once
#include <gb/gb.h>
#include <stdint.h>
#include "art.h"

static void label(uint8_t x, uint8_t y, const char *s) {
    while (*s) {
        char c = *s++;
        uint8_t glyph = c >= 'A' && c <= 'Z' ? c - 'A' + 10 :
                        c >= '0' && c <= '9' ? c - '0' : c == '/' ? 36 : 37;
        set_bkg_tile_xy(x++, y, glyph);
    }
}

static void digits(uint8_t x, uint8_t y, uint8_t value, uint8_t count) {
    while (count) {
        set_bkg_tile_xy(x + --count, y, value % 10);
        value /= 10;
    }
}

static void panel(uint8_t y) {
    for (uint8_t x = 0; x < 20; ++x) set_bkg_tile_xy(x, y, RULE);
}

static void picture(uint8_t x, uint8_t y, const uint8_t *map, uint8_t side) {
    set_bkg_tiles(x, y, side, side, map);
}

static void chime(uint16_t pitch) {
    NR21_REG = 0x82;
    NR22_REG = 0x92;
    NR23_REG = pitch;
    NR24_REG = 0x80 | (pitch >> 8);
}

static void prepare(void) {
    DISPLAY_OFF;
    BGP_REG = 0xE4;
    NR52_REG = 0x80;
    NR50_REG = 0x77;
    NR51_REG = 0x22;
    set_bkg_data(0, TILE_COUNT, tiles);
    fill_bkg_rect(0, 0, 20, 18, 37);
    SHOW_BKG;
    DISPLAY_ON;
}
