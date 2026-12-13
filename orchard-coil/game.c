#include <stdint.h>
#include <gb/gb.h>
#include "art.h"

#define COLS 18
#define ROWS 12
#define CELLS (COLS * ROWS)

enum Heading { EAST, SOUTH, WEST, NORTH };
enum Scene { TITLE, PLAYING, PAUSED, OVER };

/* The launcher checks this record at frame boundaries. The validity flag is
   written last and remains set until the next round begins. */
volatile __at(0xC700) uint8_t orchard_result[8];

static uint8_t body[CELLS], occupied[CELLS];
static uint8_t tail, head, length, fruit, heading, pending, tick_interval, age, scene;
static uint16_t score, best;
static uint8_t seed;

static uint8_t next_index(uint8_t i) { return i==CELLS-1 ? 0 : i+1; }
static uint8_t prev_index(uint8_t i) { return i ? i-1 : CELLS-1; }

static void label(uint8_t x, uint8_t y, const char *s) {
    while (*s) {
        char c=*s++;
        uint8_t t=c>='A' && c<='Z' ? c-'A'+10 : c>='0' && c<='9' ? c-'0' : 37;
        set_bkg_tile_xy(x++, y, t);
    }
}
static void number(uint8_t x, uint8_t y, uint16_t n) {
    for (uint8_t i=4;i;i--) {
        set_bkg_tile_xy(x+i-1, y, n%10);
        n/=10;
    }
}
static void beep(uint16_t pitch) {
    NR21_REG=0x80; NR22_REG=0x82; NR23_REG=pitch; NR24_REG=0x80|(pitch>>8);
}
static void paint(uint8_t cell, uint8_t tile) {
    set_bkg_tile_xy(1+cell%COLS, 3+cell/COLS, tile);
}
static uint8_t ground(uint8_t cell) {
    return (cell%COLS+cell/COLS*2)%5==0 ? SPROUT : DIRT;
}
static uint8_t toward(uint8_t p, uint8_t q) {
    if (q==p+1) return EAST;
    if (p==q+1) return WEST;
    return q>p ? SOUTH : NORTH;
}
static void segment(uint8_t idx) {
    uint8_t pos=body[idx];
    if (idx==head) {paint(pos, HEAD_0+heading);return;}
    uint8_t links=1u<<toward(pos,body[next_index(idx)]);
    if (idx!=tail) links|=1u<<toward(pos,body[prev_index(idx)]);
    paint(pos,BODY_0+links);
}
static void title_screen(void) {
    scene=TITLE;
    DISPLAY_OFF;
    fill_bkg_rect(0,0,20,18,37);
    label(4,1,"ORCHARD COIL");
    set_bkg_tiles(0,3,20,9,title_map);
    label(2,13,"A  ENTER ORCHARD");
    label(2,15,"ARROWS TO STEER");
    label(2,16,"START TO PAUSE");
    DISPLAY_ON;
}

static void place_fruit(void) {
    /* Walking forward to the next free cell also terminates on a nearly full board. */
    seed=(uint8_t)(seed*73u+41u);
    fruit=seed%CELLS;
    while (occupied[fruit]) fruit=next_index(fruit);
    paint(fruit,FRUIT);
}
static void begin(void) {
    orchard_result[6]=0;
    scene=PLAYING; heading=pending=EAST; age=0; tick_interval=11;
    tail=0; head=3; length=4; score=0; seed=29;
    DISPLAY_OFF;
    fill_bkg_rect(0,0,20,18,37);
    label(1,0,"ORCHARD COIL");
    label(1,1,"SCORE"); number(7,1,0);
    fill_bkg_rect(0,2,20,1,RAIL);fill_bkg_rect(0,15,20,1,RAIL);
    fill_bkg_rect(0,3,1,12,HEDGE);fill_bkg_rect(19,3,1,12,HEDGE);
    for (uint8_t i=0;i<CELLS;i++) {occupied[i]=0;paint(i,ground(i));}
    for (uint8_t i=0;i<4;i++) {body[i]=5*COLS+i+2;occupied[body[i]]=1;}
    for (uint8_t i=0;i<4;i++) segment(i);
    fruit=5*COLS+9;paint(fruit,FRUIT);
    label(1,16,"BEST");number(6,16,best);
    DISPLAY_ON;
}
static void finish(uint8_t won) {
    scene=OVER;
    orchard_result[0]='P';orchard_result[1]='A';orchard_result[2]='S';orchard_result[3]=1;
    orchard_result[4]=(uint8_t)score;orchard_result[5]=score>>8;
    orchard_result[7]=orchard_result[4]^orchard_result[5]^0xA5;
    orchard_result[6]=0xA5;
    if (score>best) best=score;
    label(1,16,won?"FULL HARVEST      ":"HARVEST OVER      ");
    label(1,17,"A  PLANT AGAIN");
    beep(won?1799:980);
}

static void advance(void) {
    uint8_t old=body[head], pos=old;
    heading=pending;
    switch (heading) {
    case EAST: if (old%COLS==COLS-1) {finish(0);return;} pos++;break;
    case WEST: if (! (old%COLS)) {finish(0);return;} pos--;break;
    case NORTH:if (old<COLS) {finish(0);return;} pos-=COLS;break;
    default:   if (old>=CELLS-COLS) {finish(0);return;} pos+=COLS;break;
    }
    uint8_t grows=pos==fruit;
    /* The tail can be entered on the same tick that it vacates the cell. */
    if (occupied[pos] && (grows || pos!=body[tail])) {finish(0);return;}
    uint8_t old_head=head;
    if (!grows) {
        occupied[body[tail]]=0;
        paint(body[tail],ground(body[tail]));
        tail=next_index(tail);
    }
    head=next_index(head);body[head]=pos;occupied[pos]=1;
    segment(tail);segment(old_head);segment(head);
    if (grows) {
        ++length;score+=10;number(7,1,score);beep(1500+length*3u);
        if (length==CELLS) {finish(1);return;}
        if (length%4==0 && tick_interval>5) tick_interval--;
        place_fruit();
    }
}
static void steer(uint8_t keys) {
    uint8_t target=heading;
    if (keys&J_UP) target=NORTH;
    else if (keys&J_DOWN) target=SOUTH;
    else if (keys&J_LEFT) target=WEST;
    else if (keys&J_RIGHT) target=EAST;
    else return;
    if (target!=((heading+2)&3)) pending=target;
}

void main(void) {
    uint8_t previous=0;
    DISPLAY_OFF;
    BGP_REG=0xE4; NR52_REG=0x80;NR50_REG=0x77;NR51_REG=0x22;
    set_bkg_data(0,TILE_COUNT,tiles); SHOW_BKG;DISPLAY_ON;
    orchard_result[6]=0;title_screen();
    for (;;) {
        vsync();
        uint8_t down=joypad(),press=down&~previous;previous=down;
        if (scene==TITLE || scene==OVER) {
            if (press&(J_A|J_START)) begin();
        } else if (press&J_START) {
            if (scene==PLAYING) {scene=PAUSED;label(11,16," PAUSED ");}
            else {scene=PLAYING;label(11,16,"        ");}
        } else if (scene==PLAYING) {
            steer(press);
            if (++age>=tick_interval) {age=0;advance();}
        }
    }
}
