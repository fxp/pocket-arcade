#include "ui.h"

#define LEVELS 6
static const uint8_t seeds[LEVELS][9] = {
    {12, 255}, {6, 18, 255}, {2, 12, 22, 255},
    {0, 8, 16, 24, 255}, {1, 9, 12, 15, 23, 255},
    {2, 5, 8, 12, 16, 19, 22, 255}
};
static const uint8_t *const lamps[] = {lamp_00, lamp_01, lamp_10, lamp_11};
static uint8_t cells[25], cursor, level, cleared, last, moves;

static void toggle(uint8_t at) {
    cells[at] ^= 1;
    if (at >= 5) cells[at-5] ^= 1;
    if (at < 20) cells[at+5] ^= 1;
    if (at % 5) cells[at-1] ^= 1;
    if (at % 5 < 4) cells[at+1] ^= 1;
}

static void lamp(uint8_t at) {
    picture(5 + 2*(at % 5), 4 + 2*(at / 5), lamps[cells[at]*2 + (at == cursor)], 2);
}

static void board(void) {
    for (uint8_t i = 0; i < 25; i++) lamp(i);
    digits(17, 2, moves, 2);
}

static void reset_bed(void) {
    for (uint8_t i = 0; i < 25; i++) cells[i] = 1;
    for (uint8_t i = 0; seeds[level][i] != 255; i++) toggle(seeds[level][i]);
    cleared = moves = 0;
    cursor = 12;
    last = 255;
    label(1, 0, "LANTERN GROVE");
    panel(1);
    label(1, 2, "BED  /6   MOVES");
    digits(5, 2, level+1, 1);
    panel(14);
    label(1, 15, "LIGHT EVERY LANTERN");
    label(1, 16, "A FLIP   B UNDO    ");
    label(1, 17, "START RESET        ");
    board();
}

static void play(uint8_t key) {
    uint8_t old = cursor;
    if ((key & J_UP) && cursor >= 5) cursor -= 5;
    else if ((key & J_DOWN) && cursor < 20) cursor += 5;
    else if ((key & J_LEFT) && cursor % 5) cursor--;
    else if ((key & J_RIGHT) && cursor % 5 < 4) cursor++;
    if (old != cursor) { lamp(old); lamp(cursor); }
    if (key & J_START) { reset_bed(); return; }
    if ((key & J_B) && last < 25) {
        toggle(last);
        last = 255;
        if (moves) moves--;
        board();
    } else if (key & J_A) {
        toggle(cursor);
        last = cursor;
        if (moves < 99) moves++;
        board();
        for (uint8_t i = 0; i < 25; i++) {
            if (!cells[i]) { chime(1410); return; }
        }
        cleared = 1;
        chime(1840);
        label(1, 15, level+1 == LEVELS ? "GARDEN IN BLOOM    " : "THIS BED IS LIT    ");
        label(1, 16, level+1 == LEVELS ? "A PLAY AGAIN       " : "A NEXT BED         ");
        label(1, 17, "                   ");
    }
}

void main(void) {
    uint8_t previous = 0;
    prepare();
    reset_bed();
    for (;;) {
        vsync();
        uint8_t held = joypad(), key = held & ~previous;
        previous = held;
        if (cleared) {
            if (key & (J_A | J_START)) {
                level = (level+1) % LEVELS;
                reset_bed();
            }
        } else play(key);
    }
}
