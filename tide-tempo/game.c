#include "ui.h"

/* The DMG's 59.7275 video frames/second give 3583.65 frames per minute. */
#define PHASE_LIMIT 3584u
static const uint8_t *const positions[] = {
    pendulum_0, pendulum_1, pendulum_2, pendulum_3, pendulum_4, pendulum_5, pendulum_6
};
static uint8_t bpm = 96, meter = 4, beat, running, muted, rightward, last_pose = 255;
static uint16_t phase;

static void pose(uint8_t index) {
    if (index != last_pose) {
        picture(7, 3, positions[index], 6);
        last_pose = index;
    }
}

static void announce(void) {
    if (!muted) chime(beat ? 1575 : 1840);
    for (uint8_t i = 0; i < 6; i++)
        set_bkg_tile_xy(4 + 2*i, 11, i >= meter ? 37 : i == beat ? (i+1) : RULE);
}

static void controls(void) {
    digits(2, 10, bpm, 3);
    digits(16, 10, meter, 1);
    label(1, 13, running ? "A PAUSE" : "A START");
    label(11, 13, muted ? "B SOUND" : "B MUTE ");
}

static void step(uint8_t key) {
    if ((key & J_UP) && bpm < 240) bpm++;
    if ((key & J_DOWN) && bpm > 30) bpm--;
    if ((key & J_RIGHT) && meter < 6) { meter++; beat = 0; phase = 0; }
    if ((key & J_LEFT) && meter > 2) { meter--; beat = 0; phase = 0; }
    if (key & J_B) {
        muted ^= 1;
        if (muted) NR22_REG = 0;
    }
    if (key & (J_A | J_START)) {
        running ^= 1;
        beat = rightward = 0;
        phase = 0;
        if (!running) { pose(3); NR22_REG = 0; }
    }
    if (key) {
        controls();
        if (key & (J_A | J_START | J_LEFT | J_RIGHT)) {
            if (running) announce();
            else label(4, 11, "            ");
        }
    }
    if (!running) return;
    phase += bpm;
    if (phase >= PHASE_LIMIT) {
        phase -= PHASE_LIMIT;
        beat = (beat+1) % meter;
        rightward ^= 1;
        announce();
    }
    uint8_t pos = (phase * 7u) / PHASE_LIMIT;
    pose(rightward ? 6-pos : pos);
}

void main(void) {
    uint8_t previous = 0, repeat = 0;
    prepare();
    label(1, 0, "TIDE TEMPO");
    panel(1);
    label(6, 10, "BPM   BAR");
    panel(12);
    label(1, 15, "UP DOWN    TEMPO");
    label(1, 16, "LEFT RIGHT METER");
    pose(3);
    controls();
    for (;;) {
        vsync();
        uint8_t held = joypad(), key = held & ~previous;
        if (held != previous) repeat = 20;
        else if (held & (J_UP | J_DOWN)) {
            if (repeat) repeat--;
            else { key |= held & (J_UP | J_DOWN); repeat = 3; }
        }
        previous = held;
        step(key);
    }
}
