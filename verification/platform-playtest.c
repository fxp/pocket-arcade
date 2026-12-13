/* Use a four-cartridge fixture ordered HarborBreaker, OrchardCoil, PrismCrossing, ReefRunner. */
#include "library.h"
#include "retro_player.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void play(int frames, uint16_t buttons) {
    while (frames--) assert(library_tick(buttons, false, -1));
}

static void check_picture(enum platform_id id, unsigned width, unsigned height) {
    unsigned w,h,changes=0;
    const uint32_t *pixels=retro_picture(&w,&h);
    assert(retro_platform()==id && pixels && w==width && h==height);
    for (unsigned i=1;i<w*h;i++) changes+=pixels[i]!=pixels[i-1];
    assert(changes>200);
    printf("%s: %ux%u, %u pixel transitions\n",platforms[id].label,w,h,changes);
}

static void verify_stage(const char *slug, const char *route, unsigned rest) {
    play(3,START); play(40,0);
    for (; *route; route++) {
        uint16_t button=(*route=='U')?UP:(*route=='D')?DOWN:(*route=='L')?LEFT:RIGHT;
        play(2,button); play(rest,0);
    }
    char path[1024];
    snprintf(path,sizeof(path),"%s/%s",getenv("POCKET_SCORE_DIR"),slug);
    FILE *file=fopen(path,"r");
    assert(file);
    unsigned score=0;
    assert(fscanf(file,"%u",&score)==1 && score==1);
    fclose(file);
}

static void next(void) {
    assert(!library_tick(0,true,-1));
    assert(retro_platform()==PLATFORM_COUNT);
    assert(!library_tick(RIGHT,false,-1));
    assert(!library_tick(0,false,-1));
    assert(library_tick(A,false,-1));
    play(90,0);
}

int main(int argc, char **argv) {
    assert(argc==2 && getenv("POCKET_SCORE_DIR") && library_open(argv[1]));
    assert(library_tick(A,false,-1)); play(90,0); check_picture(FC,256,240);
    next();
    assert(retro_platform()==PLATFORM_COUNT);
    unsigned ink=0;
    for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++) ink+=screen[y][x]!=0;
    assert(ink>100 && ink<WIDTH*HEIGHT);
    puts("GAME BOY: 160x144");
    next(); check_picture(SFC,512,224);
    verify_stage("prism-crossing","DLD",45);
    next(); check_picture(MD,320,224);
    verify_stage("reef-runner","DDRRDRRRURUURRRRRDDDDDLDRRRD",4);
    assert(!library_tick(0,true,-1) && retro_platform()==PLATFORM_COUNT);
    assert(!library_tick(LEFT,false,-1));
    assert(!library_tick(0,false,-1));
    assert(library_tick(A,false,-1)); play(70,0); check_picture(SFC,512,224);
    library_close();
    puts("Menu launch, return, reselection and both first-stage clears passed.");
    return 0;
}
