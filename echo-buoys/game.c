#include "ui.h"

enum { IDLE, PLAYBACK, LISTEN, FAILED, COMPLETE };
enum { ROUNDS = 8, NONE = 4 };
static const uint8_t *const buoys[4][2] = {
    {buoy_00, buoy_01}, {buoy_10, buoy_11}, {buoy_20, buoy_21}, {buoy_30, buoy_31}
};
static const uint8_t x[] = {8, 4, 8, 12}, y[] = {3, 7, 10, 7};
static const uint8_t keys[] = {J_UP, J_LEFT, J_DOWN, J_RIGHT};
static const uint16_t tones[] = {1547, 1650, 1714, 1798};
static uint8_t sequence[ROUNDS], round_no, state, index, active, timer, rng;

static void highlight(uint8_t next) {
    if (active < NONE) picture(x[active], y[active], buoys[active][0], 3);
    active = next;
    if (next < NONE) {
        picture(x[next], y[next], buoys[next][1], 3);
        chime(tones[next]);
    }
}

static void playback(void) {
    state = PLAYBACK;
    index = 0;
    timer = 22;
    highlight(NONE);
    digits(16, 0, round_no, 1);
    label(1, 15, "WATCH THE SIGNAL   ");
    label(1, 16, "                   ");
}

static void start(void) {
    if (!rng) rng = 117;
    for (uint8_t i = 0; i < ROUNDS; i++) {
        rng ^= rng << 3;
        rng ^= rng >> 5;
        rng ^= rng << 1;
        sequence[i] = rng >> 6;
    }
    round_no = 1;
    playback();
}

static void step(uint8_t key) {
    if (state == IDLE || state == FAILED || state == COMPLETE) {
        rng += 7;
        if (key & (J_A | J_START)) start();
        return;
    }
    if (state == PLAYBACK) {
        if (--timer) return;
        if (active != NONE) { highlight(NONE); timer = 9; }
        else if (index < round_no) { highlight(sequence[index++]); timer = 24; }
        else {
            state = LISTEN;
            index = 0;
            label(1, 15, "YOUR TURN          ");
            label(1, 16, "D PAD ECHO B REPLAY");
        }
        return;
    }
    if (timer && !--timer) highlight(NONE);
    if (key & J_B) { playback(); return; }
    if (index == round_no) {
        if (timer) return;
        if (round_no < ROUNDS) { round_no++; playback(); }
        else {
            state = COMPLETE;
            label(1, 15, "HARBOR IN HARMONY  ");
            label(1, 16, "A SAIL AGAIN       ");
        }
        return;
    }
    for (uint8_t d = 0; d < NONE; d++) {
        if (!(key & keys[d])) continue;
        highlight(d);
        timer = 12;
        if (d != sequence[index]) {
            state = FAILED;
            label(1, 15, "SIGNAL LOST        ");
            label(1, 16, "A TRY AGAIN        ");
        } else index++;
        return;
    }
}

void main(void) {
    uint8_t previous = 0;
    prepare();
    label(1, 0, "ECHO BUOYS     0/8");
    panel(1);
    panel(14);
    active = NONE;
    for (uint8_t i = 0; i < NONE; i++) picture(x[i], y[i], buoys[i][0], 3);
    label(1, 15, "REPEAT THE SIGNAL");
    label(1, 16, "A SET SAIL");
    for (;;) {
        vsync();
        uint8_t held = joypad();
        step(held & ~previous);
        previous = held;
    }
}
