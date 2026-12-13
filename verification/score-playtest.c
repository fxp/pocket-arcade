/* Use ordinary controller input through the same emulator entry points as the handheld library. */
#include "emulator.h"
#include "retro_player.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void play(int frames,uint8_t buttons) {
    for(int i=0;i<frames;i++)assert(game_frame(buttons,-1));
}
static unsigned best(const char *slug) {
    char path[1024];
    const char *root=getenv("POCKET_SCORE_DIR");
    snprintf(path,sizeof(path),"%s/%s",root?root:"/data/pocket-arcade/scores/best",slug);
    FILE *f=fopen(path,"r");unsigned n=0;
    if(f){assert(fscanf(f,"%u",&n)==1);fclose(f);}return n;
}
int main(int argc,char **argv) {
    assert(argc==3);
    assert(game_open(argv[1]));
    play(160,0);play(3,A);play(220,0);
    assert(best("orchard-coil")>=10);
    game_close();
    assert(game_open(argv[2]));
    play(140,0);play(3,START);play(20,0);
    for(int n=0;n<80;n++){play(3,LEFT|A);play(20,LEFT);}
    unsigned w,h;
    const uint32_t *pic=retro_picture(&w,&h);assert(pic && w==256 && h>=224);
    unsigned changes=0;
    for(unsigned i=1;i<w*h;i++)if(pic[i]!=pic[i-1])changes++;
    assert(changes>100 && best("harbor-breaker")>=10);
    game_close();
    printf("Game Boy %u points; Famicom %u points; color frame %ux%u.\n",best("orchard-coil"),best("harbor-breaker"),w,h);
}
