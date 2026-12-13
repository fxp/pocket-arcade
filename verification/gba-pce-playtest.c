/* Launch from a library containing MoonbellCircuit.pce and SunwireSprint.gba. */
#include "library.h"
#include "retro_player.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void frames(unsigned count, uint16_t held) {
    while (count--) assert(library_tick(held,false,-1));
}

static void tap(uint16_t button) {
    frames(2,button);
    frames(2,0);
}

static void check_video(enum platform_id id, unsigned expected_w, unsigned expected_h) {
    unsigned w,h,edges=0;
    const uint32_t *pixels=retro_picture(&w,&h);
    assert(retro_platform()==id && pixels && w==expected_w && h==expected_h);
    for (unsigned i=1;i<w*h;i++) edges+=pixels[i]!=pixels[i-1];
    assert(edges>100);
    printf("%s %ux%u (%u changed pixel pairs)\n",platforms[id].label,w,h,edges);
}

static void check_first_clear(const char *slug) {
    char path[1024];
    snprintf(path,sizeof(path),"%s/%s",getenv("POCKET_SCORE_DIR"),slug);
    FILE *in=fopen(path,"r");
    unsigned score=0;
    assert(in && fscanf(in,"%u",&score)==1 && score==1);
    fclose(in);
}

static void choose(uint16_t direction) {
    assert(!library_tick(0,true,-1));
    assert(retro_platform()==PLATFORM_COUNT);
    assert(!library_tick(direction,false,-1));
    assert(!library_tick(0,false,-1));
    assert(library_tick(A,false,-1));
    frames(90,0);
}

int main(int argc,char **argv) {
    assert(argc==2 && getenv("POCKET_SCORE_DIR") && library_open(argv[1]));
    assert(library_tick(A,false,-1));
    frames(90,0);
    check_video(PCE,256,243);
    tap(START); frames(20,0);
    tap(A); tap(RIGHT); tap(RIGHT); tap(A); frames(20,0);
    check_first_clear("moonbell-circuit");

    choose(RIGHT);
    check_video(GBA,240,160);
    frames(2,A); frames(1,0);
    const int lanes[]={1,0,2,1,0,1};
    int current=1;
    for (unsigned i=0;i<sizeof(lanes)/sizeof(lanes[0]);i++) {
        unsigned wait=116;
        while (current!=lanes[i]) {
            int delta=current<lanes[i]?1:-1;
            tap(delta>0?DOWN:UP);
            current+=delta;
            wait-=4;
        }
        frames(wait,0);
    }
    frames(12,0);
    check_first_clear("sunwire-sprint");
    choose(LEFT);
    check_video(PCE,256,243);
    library_close();
    puts("PCE -> GBA -> PCE and both first stages passed.");
}
