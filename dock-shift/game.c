#include <gb/gb.h>
#include <stdint.h>
#include "art.h"

#define WIDTH 10
#define HEIGHT 6
#define CELLS (WIDTH * HEIGHT)
#define ART_TILE 40
#define TITLE_TILE 64

enum Piece { FLOOR, WALL, MARK, CRATE, DELIVERED, WORKER };
enum Screen { TITLE, PLAY, CLEAR };
static const char levels[][CELLS + 1] = {
    "##########" "#        #" "# @$ .   #" "#   ##   #" "#        #" "##########",
    "##########" "#     .  #" "#   $    #" "# @ ##   #" "#        #" "##########",
    "##########" "#     .  #" "#  $ ##  #" "#. $     #" "#     @  #" "##########",
    "##########" "#  #   . #" "#   $ #  #" "# . $    #" "#   # @  #" "##########",
    "##########" "# .  #   #" "#   $  . #" "# # $$   #" "# @  # . #" "##########"
};
#define LEVEL_COUNT (sizeof(levels) / sizeof(levels[0]))
static uint8_t terrain[CELLS], boxes[CELLS];
static uint8_t worker, remaining, level, screen;
static uint16_t moves;
static const char title[] = "DOCK SHIFT";

static uint8_t glyph(char c) {
    if (c >= 'A' && c <= 'Z') return 11 + c - 'A';
    if (c >= '0' && c <= '9') return 1 + c - '0';
    return 0;
}

static void load_graphics(void) {
    uint8_t data[16] = {0};
    uint8_t i, x, y, q, shade, lo, hi;
    set_bkg_data(0, 1, data);
    for (i = 0; i < 36; i++) {
        for (y = 0; y < 7; y++)
            data[2*y] = data[2*y+1] = font[i][y] << 2;
        set_bkg_data(1+i, 1, data);
    }
    for (i = 0; i < 6; i++) {
        for (q = 0; q < 4; q++) {
            for (y = 0; y < 8; y++) {
                lo = hi = 0;
                for (x = 0; x < 8; x++) {
                    shade = art[i][y+(q/2)*8][x+(q%2)*8] - '0';
                    lo = (lo << 1) | (shade & 1);
                    hi = (hi << 1) | (shade >> 1);
                }
                data[2*y] = lo;
                data[2*y+1] = hi;
            }
            set_bkg_data(ART_TILE + i*4 + q, 1, data);
        }
    }
    for (i = 0; title[i]; i++) {
        uint8_t g = glyph(title[i]);
        for (q = 0; q < 4; q++) {
            for (y = 0; y < 8; y++) {
                uint8_t row = y/2 + (q/2)*4;
                uint8_t bits = (g && row < 7) ? font[g-1][row] << 2 : 0;
                lo = 0;
                for (x = 0; x < 8; x++)
                    lo = (lo << 1) | ((bits >> (7 - x/2 - (q%2)*4)) & 1);
                data[y*2] = data[y*2+1] = lo;
            }
            set_bkg_data(TITLE_TILE + i*4 + q, 1, data);
        }
    }
}

static void label(uint8_t x, uint8_t y, const char *s) {
    while (*s) set_bkg_tile_xy(x++, y, glyph(*s++));
}
static void stamp(uint8_t x, uint8_t y, uint8_t base) {
    uint8_t quad[] = {base, base+1, base+2, base+3};
    set_bkg_tiles(x, y, 2, 2, quad);
}
static void draw_cell(uint8_t pos) {
    uint8_t piece = terrain[pos];
    if (pos == worker) piece = WORKER;
    else if (boxes[pos]) piece = (piece == MARK) ? DELIVERED : CRATE;
    stamp((pos % WIDTH)*2, 2+(pos/WIDTH)*2, ART_TILE+piece*4);
}
static void hud(void) {
    uint16_t value = moves;
    uint8_t x = 18;
    for (uint8_t i = 0; i < 3; i++) {
        set_bkg_tile_xy(x--, 0, 1 + value%10);
        value /= 10;
    }
}
static void chime(uint16_t pitch) {
    NR21_REG = 0x80;
    NR22_REG = 0x81;
    NR23_REG = pitch;
    NR24_REG = 0x80 | (pitch >> 8);
}
static void show_title(void) {
    screen = TITLE;
    fill_bkg_rect(0, 0, 20, 18, 0);
    for (uint8_t i = 0; title[i]; i++) stamp(i*2, 3, TITLE_TILE+i*4);
    stamp(5, 7, ART_TILE+WORKER*4);
    stamp(9, 7, ART_TILE+CRATE*4);
    stamp(13, 7, ART_TILE+MARK*4);
    label(2, 11, "PUSH EACH CRATE");
    label(3, 12, "ONTO A MARK");
    label(4, 16, "PRESS START");
}
static void begin_level(void) {
    screen = PLAY;
    remaining = 0;
    moves = 0;
    fill_bkg_rect(0, 0, 20, 18, 0);
    label(1, 0, "DOCK");
    set_bkg_tile_xy(6, 0, 2+level);
    label(10, 0, "MOVES");
    hud();
    label(1, 16, "D PAD MOVE");
    label(13, 16, "B RESET");
    for (uint8_t i = 0; i < CELLS; i++) {
        char c = levels[level][i];
        terrain[i] = (c == '#') ? WALL : (c == '.') ? MARK : FLOOR;
        boxes[i] = (c == '$');
        remaining += boxes[i];
        if (c == '@') worker = i;
    }
    for (uint8_t i = 0; i < CELLS; i++) draw_cell(i);
}

static void step(int8_t delta) {
    uint8_t from = worker, next = worker + delta;
    if (terrain[next] == WALL) return;
    if (boxes[next]) {
        uint8_t beyond = next + delta;
        if (terrain[beyond] == WALL || boxes[beyond]) return;
        if (terrain[next] == MARK) remaining++;
        if (terrain[beyond] == MARK) remaining--;
        boxes[next] = 0;
        boxes[beyond] = 1;
        draw_cell(beyond);
        chime(terrain[beyond] == MARK ? 1770 : 1250);
    }
    worker = next;
    draw_cell(from);
    draw_cell(next);
    if (moves < 999) moves++;
    hud();
    if (!remaining) {
        screen = CLEAR;
        fill_bkg_rect(0, 15, 20, 3, 0);
        if (level+1 == LEVEL_COUNT) {
            label(2, 15, "ALL DOCKS CLEAR");
            label(3, 17, "A  PLAY AGAIN");
        } else {
            label(4, 15, "DOCK CLEARED");
            label(4, 17, "A  NEXT DOCK");
        }
    }
}

void main(void) {
    uint8_t previous = 0, held_direction = 0, delay = 0;
    DISPLAY_OFF;
    BGP_REG = 0xe4;
    load_graphics();
    NR52_REG = 0x80;
    NR50_REG = 0x77;
    NR51_REG = 0x22;
    show_title();
    SHOW_BKG;
    DISPLAY_ON;
    while (1) {
        vsync();
        uint8_t keys = joypad();
        uint8_t pressed = keys & ~previous;
        uint8_t direction = keys & (J_UP | J_DOWN | J_LEFT | J_RIGHT);
        previous = keys;
        if (screen == TITLE && (pressed & (J_START | J_A))) {
            level = 0;
            begin_level();
        } else if (screen == CLEAR && (pressed & (J_START | J_A))) {
            level++;
            if (level == LEVEL_COUNT) show_title();
            else begin_level();
        } else if (screen == PLAY) {
            if (pressed & J_B) begin_level();
            else if (direction && (direction != held_direction || !delay)) {
                if (direction & J_LEFT) step(-1);
                else if (direction & J_RIGHT) step(1);
                else if (direction & J_UP) step(-WIDTH);
                else step(WIDTH);
                delay = direction == held_direction ? 6 : 12;
            } else if (delay) delay--;
        }
        held_direction = direction;
    }
}
