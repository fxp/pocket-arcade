#include "gallery.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "gallery-games.h"

struct sprite { char key[64]; uint16_t w,h; uint32_t offset; };
_Static_assert(sizeof(struct sprite)==72,"PAG1 layout");
struct atlas { const uint8_t *data; const struct sprite *table; unsigned count; };
static struct atlas main_pack, covers[2];
static uint32_t colors[65536];
uint32_t gallery_image[GALLERY_H][GALLERY_W];
unsigned gallery_revision;

static bool load(struct atlas *atlas,const char *path) {
    int fd=open(path,O_RDONLY);
    if(fd<0)return false;
    struct stat st;
    if(fstat(fd,&st) || st.st_size<8){close(fd);return false;}
    size_t size=(size_t)st.st_size;
    const uint8_t *p=mmap(NULL,size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    if(p==MAP_FAILED)return false;
    uint32_t n;memcpy(&n,p+4,sizeof(n));
    const struct sprite *t=(const struct sprite *)(p+8);
    bool valid=!memcmp(p,"PAG1",4) && n<100000 && n<=(size-8)/sizeof(*t);
    for(unsigned i=0;valid && i<n;i++)
        valid=t[i].key[63]==0 && (!i || strcmp(t[i-1].key,t[i].key)<0) &&
            t[i].w && t[i].h && t[i].offset>=8+n*sizeof(*t) && !(t[i].offset&1) &&
            t[i].offset<=size && (size_t)t[i].w*t[i].h<=(size-t[i].offset)/2;
    if(!valid){munmap((void *)p,size);return false;}
    *atlas=(struct atlas){p,t,n};
    return true;
}
bool gallery_load(void){
    if(main_pack.data)return true;
    const char *env=getenv("POCKET_GALLERY");
    if(!(env && load(&main_pack,env)) &&
       !load(&main_pack,"/usr/local/share/pocket-ui/gallery.pak") &&
       !load(&main_pack,"/data/pocket-arcade/stock/gallery.pak"))return false;
    for(unsigned c=0;c<65536;c++){
        unsigned r=c>>11,g=(c>>5)&63,b=c&31;
        colors[c]=0xff000000|((r*255/31)<<16)|((g*255/63)<<8)|(b*255/31);
    }
    return true;
}
static const struct sprite *lookup(const struct atlas *a,const char *key){
    unsigned lo=0,hi=a->count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        int cmp=strcmp(key,a->table[mid].key);
        if(!cmp)return a->table+mid;
        if(cmp<0)hi=mid;else lo=mid+1;
    }
    return NULL;
}
static bool blit(const struct atlas *a,const char *key,int x,int y){
    const struct sprite *s=lookup(a,key);
    if(!s || x<0 || y<0 || x+s->w>GALLERY_W || y+s->h>GALLERY_H)return false;
    const uint16_t *src=(const uint16_t *)(a->data+s->offset);
    for(int j=0;j<s->h;j++)
        for(int i=0;i<s->w;i++)gallery_image[y+j][x+i]=colors[*src++];
    return true;
}
bool gallery_sprite(const char *family,const char *key,int x,int y){
    char path[128];snprintf(path,sizeof(path),"%s/%s",family,key?key:"other");
    return blit(&main_pack,path,x,y);
}
bool gallery_cover(unsigned slot,const char *id,int x,int y){
    static bool tried[2];
    if(slot>=2)return false;
    if(!tried[slot]){
        char path[80];snprintf(path,sizeof(path),"/data/pocket-arcade/stock/covers-TF%u.pak",slot+1);
        load(&covers[slot],path);tried[slot]=true;
    }
    return blit(covers+slot,id,x,y);
}
void gallery_box(int x,int y,int w,int h,uint32_t color){
    if(x<0 || y<0 || x+w>GALLERY_W || y+h>GALLERY_H)return;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++)gallery_image[y+j][x+i]=color|0xff000000;
}
void gallery_border(int x,int y,int w,int h,uint32_t c,int t){
    gallery_box(x,y,w,t,c);gallery_box(x,y+h-t,w,t,c);
    gallery_box(x,y,t,h,c);gallery_box(x+w-t,y,t,h,c);
}
void gallery_page(const char *name){
    if(!gallery_sprite("base",name,0,0))gallery_box(0,0,640,480,UI_PAPER);
    gallery_revision++;
}
static uint32_t next_code(const unsigned char **p){
    unsigned c=*(*p)++;
    if(c<128)return c;
    int n=c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:0;
    if(!n)return '?';
    c&=(1u<<(6-n))-1;
    while(n--){unsigned b=**p;if((b&0xc0)!=0x80)return '?'; (*p)++;c=(c<<6)|(b&63);}
    return c;
}
void gallery_text(int x,int y,const char *s,uint32_t color,int limit){
    const unsigned char *p=(const unsigned char *)s;
    while(*p && x<limit){
        char key[20];snprintf(key,sizeof(key),"g/%x",next_code(&p));
        const struct sprite *g=lookup(&main_pack,key);
        if(!g)g=lookup(&main_pack,"g/3f");
        if(!g || x<0 || y<0 || x+g->w>limit || x+g->w>640 || y+g->h>480)return;
        const uint16_t *src=(const uint16_t *)(main_pack.data+g->offset);
        for(int j=0;j<g->h;j++)for(int i=0;i<g->w;i++){
            unsigned a=(*src++>>11);
            if(!a)continue;
            uint32_t *dest=&gallery_image[y+j][x+i], v=0xff000000;
            for(int shift=0;shift<=16;shift+=8)
                v|=((((color>>shift)&255)*a+((*dest>>shift)&255)*(31-a))/31)<<shift;
            *dest=v;
        }
        x+=g->w;
    }
}
const char *gallery_game_id(const char *name){
    for(unsigned i=0;i<sizeof(gallery_titles)/sizeof(*gallery_titles);i++)
        if(!strcasecmp(name,gallery_titles[i].name))return gallery_titles[i].id;
    return NULL;
}
void gallery_tile(int x,int y,const char *id,const char *fallback,const char *platform,bool selected){
    if(!id || !gallery_sprite("tile",id,x,y)){
        gallery_sprite("tile","other",x,y);
        gallery_text(x+8,y+88,fallback,UI_INK,x+186);
        gallery_text(x+8,y+112,platform,UI_MUTED,x+186);
    }
    gallery_border(x-2,y-2,196,146,selected?UI_FOCUS:0xb8c4b8,selected?3:1);
}
