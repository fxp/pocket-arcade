#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "gallery.h"

enum { W=640, H=480, LABEL_W=480, LABEL_H=24, LABEL_BYTES=1440, PER_PAGE=4 };
static const char *const card_name[] = {"TF1","TF2"};
static const char base[] = "/data/pocket-arcade/stock";
static const char launch_path[] = "/usr/local/bin/card-launch";

struct entry { char id[65], platform[33], format[17], name[256]; unsigned slot; };
struct group { char name[33]; size_t first, count; };
struct card { size_t *indices, count; struct group *groups; size_t group_count; };
struct catalog {
    struct entry *rows;
    size_t count;
    struct card card[2];
    const unsigned char *labels;
};
struct navigation { unsigned slot; bool titles; size_t group[2], selected; };
struct screen {
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    unsigned char *mem;
    unsigned left, top;

};

static volatile sig_atomic_t stopping;

static bool token(const char *s, size_t limit) {
    if (!*s || strlen(s) > limit) return false;
    for (; *s; ++s) {
        unsigned c=(unsigned char)*s;
        if (!isalnum(c) && c!='-' && c!='_') return false;
    }
    return true;
}

static void catalog_free(struct catalog *c) {
    for (int i=0;i<2;++i) { free(c->card[i].indices); free(c->card[i].groups); }
    if (c->labels) munmap((void *)c->labels,c->count*LABEL_BYTES);
    free(c->rows);
}

static bool load_catalog(struct catalog *c, const char *dir) {
    int d=open(dir,O_DIRECTORY|O_RDONLY|O_CLOEXEC);
    if (d<0) return false;
    int index_fd=openat(d,"games.tsv",O_RDONLY|O_CLOEXEC);
    int atlas=openat(d,"labels.bin",O_RDONLY|O_CLOEXEC);
    close(d);
    FILE *fp=index_fd<0 ? NULL : fdopen(index_fd,"r");
    struct stat st;
    bool ok=fp && atlas>=0 && fstat(atlas,&st)==0 && S_ISREG(st.st_mode) &&
            st.st_size>0 && st.st_size%LABEL_BYTES==0 && st.st_size/LABEL_BYTES<=100000;
    if (!ok) goto done;
    size_t expected=(size_t)st.st_size/LABEL_BYTES;
    c->rows=calloc(expected,sizeof(*c->rows));
    char *line=NULL;
    size_t capacity=0;
    ssize_t n;
    ok=c->rows!=NULL;
    while (ok && (n=getline(&line,&capacity,fp))>=0) {
        if (c->count>=expected || n>8192 || memchr(line,0,(size_t)n)) { ok=false; break; }
        line[strcspn(line,"\r\n")]=0;
        char *p=line, *field[6];
        for (int i=0;i<6;++i) field[i]=strsep(&p,"\t");
        if (p || !field[5] || !token(field[0],64) || !token(field[1],32) ||
            !field[2][0] || !field[3][0] || !token(field[4],16) ||
            (strcmp(field[5],"TF1") && strcmp(field[5],"TF2"))) { ok=false; break; }
        struct entry *row=&c->rows[c->count++];
        strcpy(row->id,field[0]); strcpy(row->platform,field[1]); strcpy(row->format,field[4]);
        const char *filename=strrchr(field[2],'/');
        snprintf(row->name,sizeof(row->name),"%s",filename?filename+1:field[2]);
        row->slot=(unsigned)(field[5][2]-'1');
        ++c->card[row->slot].count;
    }
    free(line);
    ok=ok && !ferror(fp) && c->count==expected;
    if (!ok) goto done;
    for (int i=0;i<2;++i) {
        struct card *card=&c->card[i];
        if (!card->count) continue;
        card->indices=calloc(card->count,sizeof(*card->indices));
        card->groups=calloc(card->count,sizeof(*card->groups));
        if (!card->indices || !card->groups) { ok=false; goto done; }
        card->count=0;
    }
    for (size_t i=0;i<c->count;++i) {
        struct entry *row=&c->rows[i];
        struct card *card=&c->card[row->slot];
        struct group *group=card->group_count ? &card->groups[card->group_count-1] : NULL;
        if (!group || strcmp(group->name,row->platform)) {
            if (group && strcmp(group->name,row->platform)>=0) { ok=false; goto done; }
            group=&card->groups[card->group_count++];
            strcpy(group->name,row->platform); group->first=card->count;
        }
        ++group->count; card->indices[card->count++]=i;
    }
    void *map=mmap(NULL,(size_t)st.st_size,PROT_READ,MAP_PRIVATE,atlas,0);
    ok=map!=MAP_FAILED;
    if (ok) c->labels=map;
done:
    if (fp) fclose(fp); else if (index_fd>=0) close(index_fd);
    if (atlas>=0) close(atlas);
    return ok;
}

static void label(int x,int y,int width,const unsigned char *bits) {
    for(int j=0;j<LABEL_H;j++)for(int i=0;i<width;i++)
        if(bits[j*60+i/8] & (0x80u>>(i%8)))gallery_image[y+j][x+i]=0xff000000|UI_INK;
}
static const struct group *current_group(const struct catalog *c,const struct navigation *n) {
    const struct card *card=&c->card[n->slot];
    return card->group_count ? &card->groups[n->group[n->slot]] : NULL;
}

static size_t choice_count(const struct catalog *c,const struct navigation *n) {
    const struct group *group=current_group(c,n);
    return n->titles && group ? group->count : c->card[n->slot].group_count;
}

static size_t selected_row(const struct catalog *c,const struct navigation *n) {
    const struct group *group=current_group(c,n);
    return c->card[n->slot].indices[group->first+n->selected];
}

static void move(const struct catalog *c,struct navigation *n,int step) {
    size_t count=choice_count(c,n);
    if (!count) return;
    size_t *cursor=n->titles ? &n->selected : &n->group[n->slot];
    long pos=(long)*cursor+step;
    if (pos<0) pos=0;
    if (pos>=(long)count) pos=(long)count-1;
    *cursor=(size_t)pos;
}

static void draw(const struct catalog *c,const struct navigation *n,const char *status,bool error) {
    const struct card *card=&c->card[n->slot];
    const struct group *group=current_group(c,n);
    size_t count=choice_count(c,n), sel=n->titles?n->selected:n->group[n->slot];
    size_t first=sel/PER_PAGE*PER_PAGE;
    char line[120];
    gallery_page(n->titles?"titles":"cards");
    if(n->titles && count) {
        label(20,65,480,c->labels+selected_row(c,n)*LABEL_BYTES);
    }else{
        snprintf(line,sizeof(line),"%s  %s    /    %zu 款游戏",card_name[n->slot],n->slot?"外置卡":"系统卡",card->count);
        gallery_text(20,65,line,UI_INK,505);
    }
    snprintf(line,sizeof(line),"%zu / %zu",count?sel/PER_PAGE+1:0,(count+PER_PAGE-1)/PER_PAGE);
    gallery_text(519,65,line,UI_MUTED,626);
    for(size_t k=0;k<PER_PAGE && first+k<count;k++){
        size_t pos=first+k;
        int x=20+(int)(k%2)*310,y=106+(int)(k/2)*150;
        gallery_box(x,y,288,128,0xfcf9ee);
        if(n->titles){
            size_t row=card->indices[group->first+pos];
            const struct entry *e=c->rows+row;
            if(!gallery_cover(e->slot,e->id,x,y)){
                const char *id=gallery_game_id(e->name);
                if(!(id && gallery_sprite("wide",id,x,y)) && !gallery_sprite("platform",e->platform,x,y))
                    gallery_sprite("platform","other",x,y);
            }
            label(x+8,y+94,271,c->labels+row*LABEL_BYTES);
        }else{
            const struct group *g=&card->groups[pos];
            if(!gallery_sprite("platform",g->name,x,y))gallery_sprite("platform","other",x,y);
            snprintf(line,sizeof(line),"%zu 款游戏",g->count);
            gallery_text(x+12,y+94,line,UI_INK,x+275);
        }
        bool hot=pos==sel;
        gallery_border(x-2,y-2,292,132,hot?UI_FOCUS:0xb8c4b8,hot?3:1);
    }
    if(!count)gallery_text(24,140,"此卡没有目录条目",UI_MUTED,617);
    if(*status)gallery_text(20,404,status,error?0xa4412c:UI_MUTED,617);
    else if(n->titles && group){
        snprintf(line,sizeof(line),"%s   /   %s   /   %zu 款游戏",card_name[n->slot],group->name,group->count);
        gallery_text(20,404,line,UI_MUTED,617);
    }
}

static uint32_t component(uint32_t intensity,struct fb_bitfield f) {
    if (!f.length || f.length>8 || f.offset+f.length>32) return 0;
    return (intensity>>(8-f.length))<<f.offset;
}

static bool screen_open(struct screen *s) {
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
    if (fd<0) return false;
    bool ok=ioctl(fd,FBIOGET_VSCREENINFO,&s->var)==0 && ioctl(fd,FBIOGET_FSCREENINFO,&s->fix)==0;
    if (ok) {
        ok=(s->var.bits_per_pixel==16 || s->var.bits_per_pixel==32) && s->var.xres>=W && s->var.yres>=H;
    }
    if (ok) {
        s->left=s->var.xoffset+(s->var.xres-W)/2; s->top=s->var.yoffset+(s->var.yres-H)/2;
        size_t row=(size_t)(s->left+W)*(s->var.bits_per_pixel/8);
        ok=row<=s->fix.line_length && (size_t)(s->top+H-1)*s->fix.line_length+row<=s->fix.smem_len;
    }
    if (ok) {
        s->mem=mmap(NULL,s->fix.smem_len,PROT_WRITE|PROT_READ,MAP_SHARED,fd,0); ok=s->mem!=MAP_FAILED;
    }
    close(fd);
    if (!ok) return false;
    return true;
}

static void present(const struct screen *s) {
    unsigned width=s->var.bits_per_pixel/8;
    for (unsigned y=0;y<H;++y) {
        unsigned char *p=s->mem+(s->top+y)*s->fix.line_length+s->left*width;
        if(width==4 && s->var.red.offset==16 && s->var.green.offset==8 &&
           s->var.blue.offset==0 && s->var.red.length==8 && s->var.green.length==8 && s->var.blue.length==8){
            memcpy(p,gallery_image[y],W*4);continue;
        }
        for(int x=0;x<W;x++){
            uint32_t v=gallery_image[y][x];
            uint32_t color=component((v>>16)&255,s->var.red)|component((v>>8)&255,s->var.green)|
                component(v&255,s->var.blue)|component(255,s->var.transp);
            memcpy(p+x*width,&color,width);
        }
    }
}

enum key { A, B, MENU, UP, DOWN, LEFT, RIGHT, L, R, KEY_TOTAL };
static const unsigned codes[KEY_TOTAL]={BTN_EAST,BTN_SOUTH,BTN_MODE,BTN_DPAD_UP,BTN_DPAD_DOWN,
                                        BTN_DPAD_LEFT,BTN_DPAD_RIGHT,BTN_TL,BTN_TR};
static bool bit(const unsigned char *bits,unsigned k) { return (bits[k/8]&(1u<<(k%8)))!=0; }

static int open_input(void) {
    for (int i=0;i<32;++i) {
        char path[48]; snprintf(path,sizeof(path),"/dev/input/event%d",i);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if (fd<0) continue;
        unsigned char keys[(KEY_MAX+8)/8]={0};
        if (ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(keys)),keys)>=0 && bit(keys,BTN_EAST) && bit(keys,BTN_DPAD_UP)) return fd;
        close(fd);
    }
    return -1;
}

static bool read_keys(int fd,unsigned *state) {
    unsigned char bits[(KEY_MAX+8)/8]={0};
    if (ioctl(fd,EVIOCGKEY(sizeof(bits)),bits)<0) return false;
    *state=0;
    for (int i=0;i<KEY_TOTAL;++i) if (bit(bits,codes[i])) *state|=1u<<i;
    return true;
}

static int64_t millis(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static void stop(int sig) { (void)sig; stopping=1; }

static int run_game(const struct entry *e) {
    pid_t child=fork();
    if (child<0) return 126;
    if (!child) {
        const char *path=access(launch_path,X_OK)?"/data/pocket-arcade/stock/card-launch":launch_path;
        execl(path,path,e->id,card_name[e->slot],(char *)NULL);
        _exit(errno==ENOENT?127:126);
    }
    int status=0;
    for (;;) {
        pid_t got=waitpid(child,&status,0);
        if (got==child) break;
        if (got<0 && errno!=EINTR) return 126;
        if (stopping) kill(child,SIGTERM);
    }
    return WIFEXITED(status)?WEXITSTATUS(status):128+(WIFSIGNALED(status)?WTERMSIG(status):0);
}

static void result_text(int code,char *buf,size_t len) {
    const char *msg=NULL;
    switch (code) {
    case 0: msg="已返回游戏目录"; break;
    case 20: msg="未找到卡或游戏文件"; break;
    case 21: msg="缺少模拟器核心"; break;
    case 22: msg="需要原厂系统或显示适配"; break;
    case 23: msg="无法读取游戏压缩包"; break;
    case 24: msg="另一场游戏正在运行"; break;
    case 126: msg="无法运行启动器"; break;
    case 127: msg="未找到启动器或依赖"; break;
    }
    if (!msg) snprintf(buf,len,"模拟器已停止   退出码 %d",code);
    else snprintf(buf,len,"%s",msg);
}

static bool preview(const char *path) {
    FILE *f=fopen(path,"wb");
    if (!f) return false;
    bool ok=fprintf(f,"P6\n%d %d\n255\n",W,H)>0;
    unsigned char line[W*3];
    for (int y=0;ok && y<H;++y) {
        for (int x=0;x<W;++x) {
            uint32_t c=gallery_image[y][x];
            line[x*3]=(unsigned char)(c>>16); line[x*3+1]=(unsigned char)(c>>8); line[x*3+2]=(unsigned char)c;
        }
        ok=fwrite(line,1,sizeof(line),f)==sizeof(line);
    }
    return fclose(f)==0 && ok;
}

static int inspect_catalog(const struct catalog *c,const char *preview_path) {
    printf("%zu indexed card locations\n",c->count);
    size_t visited=0, painted=0;
    for (unsigned slot=0;slot<2;++slot) {
        const struct card *card=&c->card[slot];
        struct navigation n={.slot=slot};
        draw(c,&n,"",false);
        printf("%s: %zu locations, %zu platforms\n",card_name[slot],card->count,card->group_count);
        for (size_t g=0;g<card->group_count;++g) {
            n.group[slot]=g; n.titles=true; n.selected=0;
            const struct group *group=current_group(c,&n);
            for (size_t i=0;i<group->count;++i) {
                size_t row=selected_row(c,&n);
                if (n.selected!=i || c->rows[row].slot!=slot || strcmp(c->rows[row].platform,group->name)) return 1;
                const unsigned char *start=c->labels+row*LABEL_BYTES;
                bool glyph=false;
                for (int b=0;b<LABEL_BYTES && !glyph;++b) glyph=start[b]!=0;
                if (!glyph) return 1;
                if (i%PER_PAGE==0) { draw(c,&n,"",false); ++painted; }
                ++visited; move(c,&n,1);
            }
            move(c,&n,-PER_PAGE); move(c,&n,PER_PAGE);
            if (n.selected+1!=group->count) return 1;
        }
    }
    printf("%zu locations validated; %zu pages rendered\n",visited,painted);
    if (preview_path) {
        struct navigation n={.slot=c->card[1].count?1:0,.titles=true};
        draw(c,&n,"",false); if (!preview(preview_path)) return 1;
    }
    return visited!=c->count;
}

int main(int argc,char **argv) {
    bool check=argc>=2 && !strcmp(argv[1],"--check");
    if ((check && (argc<3 || argc>4)) || (!check && argc!=1)) {
        fputs("usage: card-menu [--check <catalog-dir> [preview.ppm]]\n",stderr); return 2;
    }
    if(!gallery_load()){fputs("Gallery assets unavailable\n",stderr);return 1;}
    struct catalog c={0};
    bool loaded=load_catalog(&c,check?argv[2]:base);
    if (!loaded && !check) {
        catalog_free(&c); c=(struct catalog){0};
        loaded=load_catalog(&c,"/data/pocket-arcade/stock/ui");
    }
    if (!loaded) {
        fputs("Could not read a matching games.tsv and labels.bin\n",stderr); catalog_free(&c); return 1;
    }
    if (check) {
        int rc=inspect_catalog(&c,argc==4?argv[3]:NULL); catalog_free(&c); return rc;
    }
    struct sigaction sa={.sa_handler=stop}; sigemptyset(&sa.sa_mask);
    sigaction(SIGINT,&sa,NULL); sigaction(SIGTERM,&sa,NULL);
    int input=open_input();
    struct screen screen={0};
    if (input<0 || !screen_open(&screen)) {
        fputs("Gamepad or framebuffer unavailable\n",stderr); if (input>=0) close(input);
        catalog_free(&c); return 1;
    }
    struct navigation n={.slot=c.card[1].count?1:0};
    unsigned previous=0; read_keys(input,&previous);
    bool dirty=true,error=false;
    int64_t repeat_at=millis()+350;
    char status[160]="";
    while (!stopping) {
        if (dirty) { draw(&c,&n,status,error); present(&screen); dirty=false; }
        unsigned now;
        if (!read_keys(input,&now)) break;
        unsigned actions=now&~previous, dirs=now&((1u<<UP)|(1u<<DOWN)|(1u<<LEFT)|(1u<<RIGHT));
        int64_t clock=millis();
        if (now!=previous || !dirs) repeat_at=clock+350;
        else if (clock>=repeat_at) { actions|=dirs; repeat_at=clock+110; }
        previous=now;
        if (!actions) { usleep(18000); continue; }
        dirty=true; error=false; status[0]=0;
        if (actions&(1u<<MENU)) break;
        if (actions&(1u<<B)) { if (!n.titles) break; n.titles=false; continue; }
        if (actions&(1u<<A)) {
            if (!choice_count(&c,&n)) continue;
            if (!n.titles) { n.titles=true; n.selected=0; continue; }
            draw(&c,&n,"正在启动游戏",false); present(&screen);
            // Allow the launch button to rise before the emulator starts reading it.
            while (!stopping && read_keys(input,&now) && (now&(1u<<A))) usleep(18000);
            if (stopping) break;
            int result=run_game(&c.rows[selected_row(&c,&n)]);
            result_text(result,status,sizeof(status)); error=result!=0;
            // The emulator may have panned the framebuffer while it owned the screen.
            munmap(screen.mem,screen.fix.smem_len);
            if (!screen_open(&screen)) { screen.mem=NULL; break; }
            if (!read_keys(input,&previous)) break;
            repeat_at=millis()+350;
            continue;
        }
        if(actions&(1u<<UP))move(&c,&n,-2);
        else if(actions&(1u<<DOWN))move(&c,&n,2);
        else if(actions&(1u<<LEFT))move(&c,&n,-1);
        else if(actions&(1u<<RIGHT))move(&c,&n,1);
        else if(actions&((1u<<L)|(1u<<R))){
            if(n.titles)move(&c,&n,(actions&(1u<<L))?-PER_PAGE:PER_PAGE);
            else n.slot=(actions&(1u<<L))?0:1;
        }
    }
    if (screen.mem) munmap(screen.mem,screen.fix.smem_len);
    close(input); catalog_free(&c); return 0;
}
