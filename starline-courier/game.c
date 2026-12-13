#include <gb/gb.h>
#include <stdint.h>
#include "art.h"

#define TARGET 12
#define SHIP_Y 116
#define WAVE_COUNT 3

typedef struct {
    uint8_t y;
    uint8_t beacon;
    uint8_t rock;
    uint8_t resolved;
    uint8_t collected;
} Wave;

enum { TITLE, FLYING, LANDED, LOST };
static Wave waves[WAVE_COUNT];
static const uint8_t lanes[] = {36, 80, 124};
static uint8_t screen_state, lane, ship_x, shields, cargo, flash;
static uint8_t wave_index, clock_left, random_state;

static uint8_t letter(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return c == '/' ? 36 : 37;
}

static void label(uint8_t x, uint8_t y, const char *text) {
    while (*text) set_bkg_tile_xy(x++, y, letter(*text++));
}

static void hud(void) {
    label(1, 0, "CARGO 00/12");
    set_bkg_tile_xy(7, 0, cargo / 10);
    set_bkg_tile_xy(8, 0, cargo % 10);
    label(14, 0, "HULL");
    set_bkg_tile_xy(19, 0, shields);
}

static void tone(uint16_t pitch, uint8_t volume) {
    NR21_REG = 0x80;
    NR22_REG = volume;
    NR23_REG = (uint8_t)pitch;
    NR24_REG = 0x80 | (pitch >> 8);
}

// A 16x16 ship or obstacle uses four 8x8 hardware sprites.
static void model(uint8_t first, uint8_t tile) {
    for (uint8_t i = 0; i != 4; ++i) set_sprite_tile(first+i, SPRITE_BASE+tile+i);
}

static void place(uint8_t first, uint8_t cx, uint8_t cy) {
    move_sprite(first,   cx,   cy+8);
    move_sprite(first+1, cx+8, cy+8);
    move_sprite(first+2, cx,   cy+16);
    move_sprite(first+3, cx+8, cy+16);
}

static void hide_model(uint8_t first) {
    for (uint8_t i = 0; i != 4; ++i) move_sprite(first+i, 0, 0);
}

static void scene(uint8_t next) {
    DISPLAY_OFF;
    screen_state = next;
    set_bkg_tiles(0,0,20,18,city_map);
    for (uint8_t i = 0; i != 28; ++i) move_sprite(i, 0, 0);
    if (screen_state == FLYING) {
        hud();
        place(0, ship_x, SHIP_Y);
    } else if (screen_state == TITLE) {
        label(2, 1, "STARLINE COURIER");
        label(2, 9, "CATCH 12 BEACONS");
        label(3, 11, "DODGE THE ROCKS");
        label(3, 13, "LEFT / RIGHT");
        label(4, 16, "PRESS START");
        place(0, 48, 46);
    } else {
        label(2, 3, screen_state == LANDED ? "CARGO DELIVERED" : "SIGNAL LOST");
        hud();
        place(0, 80, 83);
        label(4, 15, "A TO REPLAY");
    }
    DISPLAY_ON;
}

static void start_run(void) {
    lane = 1;
    ship_x = lanes[lane];
    cargo = flash = wave_index = clock_left = 0;
    random_state = 0x9d;
    shields = 3;
    for (uint8_t i = 0; i != WAVE_COUNT; ++i) waves[i].y = 0;
    scene(FLYING);
}

static uint8_t next_random(void) {
    random_state = (random_state >> 1) ^ ((random_state & 1) ? 0xb8 : 0);
    return random_state;
}

static void spawn(void) {
    Wave *w = &waves[wave_index];
    w->beacon = next_random() % 3;
    w->rock = (w->beacon + 1 + (next_random() & 1)) % 3;
    w->y = 24;
    w->resolved = w->collected = 0;
    if (++wave_index == WAVE_COUNT) wave_index = 0;
    clock_left = cargo >= 8 ? 35 : 49;
}

static uint8_t in_lane(uint8_t target) {
    return ship_x + 10 >= lanes[target] && ship_x <= lanes[target] + 10;
}

static void advance_wave(uint8_t i) {
    Wave *w = &waves[i];
    if (!w->y) return;
    uint8_t first = 4+i*8;
    w->y += cargo >= 8 ? 2 : 1;
    if (!w->resolved && w->y >= SHIP_Y-3) {
        w->resolved = 1;
        if (in_lane(w->beacon)) {
            w->collected = 1;
            ++cargo;
            tone(1740 + cargo*9, 0xa2);
            if (cargo == TARGET) { scene(LANDED); return; }
            hud();
        } else if (in_lane(w->rock)) {
            --shields;
            flash = 25;
            tone(520, 0xb4);
            if (!shields) { scene(LOST); return; }
            hud();
        }
    }
    if (w->y > 135) {
        w->y = 0;
        hide_model(first);
        hide_model(first+4);
    } else {
        if (w->collected) hide_model(first);
        else place(first, lanes[w->beacon], w->y);
        place(first+4, lanes[w->rock], w->y);
    }
}

static void fly(uint8_t pressed) {
    if ((pressed & J_LEFT) && lane) --lane;
    if ((pressed & J_RIGHT) && lane < 2) ++lane;
    if (ship_x < lanes[lane]) ship_x += 4;
    if (ship_x > lanes[lane]) ship_x -= 4;
    if (flash) --flash;
    if (flash & 4) hide_model(0); else place(0, ship_x, SHIP_Y);
    if (clock_left) --clock_left;
    if (!clock_left) spawn();
    for (uint8_t i = 0; i != WAVE_COUNT && screen_state == FLYING; ++i) advance_wave(i);
}

void main(void) {
    DISPLAY_OFF;
    LCDC_REG |= LCDCF_BG8000;
    BGP_REG = 0xe4;
    OBP0_REG = 0xd0;
    set_sprite_data(0, TILE_COUNT, tiles);
    SPRITES_8x8;
    model(0, 0);
    for (uint8_t i = 0; i != WAVE_COUNT; ++i) {
        model(4+i*8, 4);
        model(8+i*8, 8);
    }
    NR52_REG = 0x80; NR50_REG = 0x77; NR51_REG = 0x22;
    SHOW_BKG; SHOW_SPRITES;
    scene(TITLE);
    uint8_t last = 0;
    while (1) {
        vsync();
        uint8_t keys = joypad(), pressed = keys & ~last;
        last = keys;
        if (screen_state == FLYING) fly(pressed);
        else if (pressed & (J_START | J_A)) start_run();
    }
}
