#include "scores.h"
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/file.h>

enum adapter { NONE, SNAKE, BRICKS, CARGO, BUOYS, LAMPS, DOCKS, ATLAS, PRISM, REEF, SUNWIRE, MOONBELL };
struct score_game {const char *file,*slug;unsigned max,step;};
static const struct score_game games[]={
    {NULL,NULL,0,0},{"OrchardCoil.gb","orchard-coil",2120,10},{"HarborBreaker.nes","harbor-breaker",1240,10},
    {"StarlineCourier.gb","starline-courier",12,1},{"EchoBuoys.gb","echo-buoys",8,1},
    {"LanternGrove.gb","lantern-grove",6,1},{"DockShift.gb","dock-shift",5,1},{"MistAtlas.gb","mist-atlas",16,1},
    {"PrismCrossing.sfc","prism-crossing",6,1},{"ReefRunner.md","reef-runner",3,1},
    {"SunwireSprint.gba","sunwire-sprint",3,1},{"MoonbellCircuit.pce","moonbell-circuit",6,1}
};
static enum adapter current;
static unsigned best;

void scores_open(const char *path) {
    const char *file=strrchr(path,'/');
    file=file?file+1:path;
    current=NONE;best=0;
    for(unsigned i=1;i<sizeof(games)/sizeof(*games);i++)
        if(!strcasecmp(file,games[i].file)) {current=(enum adapter)i;break;}
}

static void record(unsigned score) {
    if(score<=best || score>games[current].max || score%games[current].step) return;
    const char *dir=getenv("POCKET_SCORE_DIR");
    if(!dir) dir="/data/pocket-arcade/scores/best";
    char path[PATH_MAX],lock[PATH_MAX],tmp[PATH_MAX];
    if(snprintf(path,sizeof(path),"%s/%s",dir,games[current].slug)>=(int)sizeof(path) ||
       snprintf(lock,sizeof(lock),"%s/.lock",dir)>=(int)sizeof(lock) ||
       snprintf(tmp,sizeof(tmp),"%s/.score-XXXXXX",dir)>=(int)sizeof(tmp)) return;
    int fd=open(lock,O_RDWR|O_CREAT|O_CLOEXEC,0600);
    if(fd<0) return;
    if(flock(fd,LOCK_EX)==0){
        unsigned old=0;
        FILE *fp=fopen(path,"r");
        if(fp){if(fscanf(fp,"%u",&old)!=1)old=0;fclose(fp);}
        if(old>=score) best=old;
        else {
            int out=mkstemp(tmp);
            if(out>=0){
                bool ok=dprintf(out,"%u\n",score)>0 && fsync(out)==0;
                if(close(out)==0 && ok && rename(tmp,path)==0){
                    best=score;
                    int folder=open(dir,O_RDONLY|O_DIRECTORY);
                    if(folder>=0){fsync(folder);close(folder);}
                } else unlink(tmp);
            }
        }
    }
    close(fd);
}
static void mailbox(const uint8_t *m) {
    if(!memcmp(m,"PAS\1",4) && m[6]==0xa5 && m[7]==(uint8_t)(m[4]^m[5]^0xa5))
        record(m[4]+256u*m[5]);
}
void scores_retro(const uint8_t *ram,size_t size) {
    if (!ram || size<0x708) return;
    if (current==BRICKS) mailbox(ram+0x700);
    if (current==PRISM || current==SUNWIRE || current==MOONBELL) record(ram[0x700]);
    // Genesis Plus GX stores 68000 words in host order.
    if (current==REEF) {
        const uint16_t word=1;
        record(ram[0x700+*(const uint8_t *)&word]);
    }
}
static bool label_at(const uint8_t *map,unsigned x,unsigned y,const char *s,bool dock) {
    const uint8_t *p=map+y*32+x;
    while(*s){
        int tile=*s==' '?(dock?0:37):*s-'A'+(dock?11:10);
        if(*p++!=tile)return false;
        s++;
    }
    return true;
}
static int atlas_progress(const uint8_t *r) {
    if(r[0]!=0xa7 || r[1]!=1 || r[3]>=8 || r[4]>=5 || r[5]>6) return -1;
    uint8_t crc=0x83;
    for(int i=1;i<=8;i++){
        crc^=r[i];
        for(int j=0;j<8;j++) crc=crc&0x80?(crc<<1)^7:crc<<1;
    }
    if(crc!=r[9])return -1;
    return r[5]>=5?16:2*r[3]+(r[4]>=2)+(r[4]>=4);
}
void scores_gb(const uint8_t *wram,const uint8_t *vram,const uint8_t *sram,size_t size) {
    const uint8_t *map=vram+0x1800;
    switch(current) {
    case SNAKE:mailbox(wram+0x700);break;
    case CARGO:
        if((label_at(map,2,3,"CARGO DELIVERED",false)||label_at(map,2,3,"SIGNAL LOST",false)) &&
           map[7]<=1 && map[8]<=9)record(10*map[7]+map[8]);
        break;
    case BUOYS:
        if(label_at(map,1,15,"HARBOR IN HARMONY",false)) record(8);
        else if(label_at(map,1,15,"SIGNAL LOST",false) && map[16]>=1 && map[16]<=8) record(map[16]-1);
        break;
    case LAMPS:
        if(label_at(map,1,15,"THIS BED IS LIT",false)||label_at(map,1,15,"GARDEN IN BLOOM",false))record(map[2*32+5]);
        break;
    case DOCKS:
        if(label_at(map,4,15,"DOCK CLEARED",true)||label_at(map,2,15,"ALL DOCKS CLEAR",true))
            if(map[6]>=2)record(map[6]-1);
        break;
    case ATLAS:
        if(size>=32 && sram){
            int a=atlas_progress(sram), b=atlas_progress(sram+16);
            int value=a<0?b:b<0?a:(uint8_t)(sram[18]-sram[2])<128?b:a;
            if(value>0)record((unsigned)value);
        }break;
    default:break;
    }
}
