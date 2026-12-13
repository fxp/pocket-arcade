/* Game Boy Advance Mode 4: race through the open wire at each relay. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define REG16(address) (*(volatile u16 *)(address))
#define REG32(address) (*(volatile u32 *)(address))
#define WIDTH 240
#define HEIGHT 160
#define PLAYER_X 47
#define START_X 222
/* mGBA frontends expose either the EWRAM map or IWRAM as system RAM. */
static void set_progress(u8 stages) {
    *(volatile u8 *)0x02000700=stages;
    *(volatile u8 *)0x03000700=stages;
}
#define A_BUTTON 1
#define START_BUTTON 8
#define UP_BUTTON 64
#define DOWN_BUTTON 128

extern const u8 scenes[4][WIDTH*HEIGHT], glyphs[37][7];
extern const u16 palette[24];

enum State { TITLE, RACING, CLEARED, CRASHED, FINISHED };
struct Race {
    enum State state;
    int stage, gate, x, lane, energy, flash, checked, ticks;
};
static const char *const names[]={"COPPER DAWN","SKYGLASS","AFTERGLOW"};
static const u8 patterns[][9]={{1,0,2,1,0,1},{2,0,1,2,1,0,2},{0,2,1,0,2,0,1,2,1}};
static const u8 lengths[]={6,7,9};
static const u8 speeds[]={2,3,4};

static void copy_scene(const u8 *src, volatile u16 *dst) {
    REG32(0x040000d4)=(u32)src;
    REG32(0x040000d8)=(u32)dst;
    REG32(0x040000dc)=0x84000000u | (WIDTH*HEIGHT/4);
    (void)REG32(0x040000dc);
}

static void span(volatile u16 *page,int x,int y,int w,u8 ink) {
    if(y<0 || y>=HEIGHT || x>=WIDTH) return;
    if(x<0){w+=x;x=0;}
    if(x+w>WIDTH)w=WIDTH-x;
    if(w<=0) return;
    volatile u16 *p=page+y*(WIDTH/2)+x/2;
    if(x&1){*p=(*p&255)|(ink<<8);++p;--w;}
    while(w>=2){*p++=ink|(ink<<8);w-=2;}
    if(w)*p=(*p&0xff00)|ink;
}

static void box(volatile u16 *page,int x,int y,int w,int h,u8 ink) {
    for(int i=0;i<h;i++)span(page,x,y+i,w,ink);
}

static void label(volatile u16 *page,int x,int y,const char *s,u8 col) {
    for(;*s;s++,x+=6){
        int g=*s==' '?36:*s>='A'?*s-'A'+10:*s-'0';
        for(int row=0;row<7;row++)
            for(int i=0;i<5;i++)
                if(glyphs[g][row]&(16>>i))span(page,x+i,y+row,1,col);
    }
}

static void beep(int pitch) {
    REG16(0x04000068)=0x92a0;
    REG16(0x0400006c)=(u16)(0xc000|pitch);
}

static void begin(struct Race *r) {
    r->state=RACING; r->gate=0; r->x=START_X; r->lane=1;
    r->energy=3; r->flash=0; r->checked=0; r->ticks=0;
    beep(1536);
}

static void tick(struct Race *r,int pressed) {
    if(r->state!=RACING){
        if(!(pressed&(A_BUTTON|START_BUTTON))) return;
        if(r->state==FINISHED || r->state==TITLE) {r->stage=0; set_progress(0);}
        else if(r->state==CLEARED) r->stage++;
        begin(r);
        return;
    }
    if((pressed&UP_BUTTON) && r->lane>0) r->lane--;
    if((pressed&DOWN_BUTTON) && r->lane<2) r->lane++;
    r->ticks++;
    r->x-=speeds[r->stage];
    if(r->flash>0)r->flash--;
    if(!r->checked && r->x<=PLAYER_X){
        r->checked=1;
        if(r->lane!=patterns[r->stage][r->gate]){
            r->flash=14;
            beep(440);
            if(--r->energy==0) r->state=CRASHED;
        }else beep(1790);
    }
    if(r->x < -9 && r->state==RACING){
        r->gate++;
        if(r->gate==lengths[r->stage]){
            set_progress((u8)(r->stage+1));
            r->state=r->stage==2?FINISHED:CLEARED;
            beep(1880);
        }else{
            r->x=START_X;
            r->checked=0;
        }
    }
}

static void render_race(volatile u16 *p,const struct Race *r) {
    copy_scene(scenes[r->stage+1],p);
    box(p,0,0,125,13,0);
    label(p,6,3,names[r->stage],6);
    box(p,158,0,82,13,0);
    label(p,163,3,"CELL",6);
    for(int i=0;i<3;i++)box(p,193+i*12,3,9,6,i<r->energy?14:3);
    for(int i=0;i<lengths[r->stage];i++) box(p,7+i*8,17,6,2,i<r->gate?15:i==r->gate?8:2);
    if(r->state==RACING){
        int safe=patterns[r->stage][r->gate];
        for(int lane=0;lane<3;lane++){
            int y=81+lane*27;
            for(int x=22-((r->ticks*speeds[r->stage])&31);x<WIDTH;x+=32)
                span(p,x,y+1,4,3);
            if(lane==safe){
                box(p,r->x-4,y-10,3,3,14); box(p,r->x+3,y-10,3,3,14);
                box(p,r->x-4,y+1,3,2,15); box(p,r->x+3,y+1,3,2,15);
                span(p,r->x-1,y-13,3,15);
            }else{
                box(p,r->x-3,y-11,7,13,0);
                box(p,r->x-2,y-10,5,11,9);
                span(p,r->x-2,y-9,3,21);span(p,r->x,y-6,3,21);span(p,r->x-2,y-3,3,21);
            }
        }
        int y=80+r->lane*27;
        u8 hull=r->flash && (r->ticks&2)?6:8;
        span(p,17+(r->ticks&3),y-3,16,14); span(p,9+(r->ticks&3),y-1,18,13);
        span(p,30,y-4,26,0); span(p,34,y-6,15,hull); span(p,39,y-8,9,15);
        span(p,30,y-3,29,hull); span(p,33,y-2,21,9);span(p,34,y,16,6);
        label(p,6,151,"SEEK THE TEAL GATE",14);
    }else{
        box(p,23,73,194,53,0);box(p,23,73,194,2,r->state==CRASHED?9:14);
        label(p,42,86,r->state==CRASHED?"SIGNAL LOST":r->state==FINISHED?"ALL CIRCUITS LIVE":"SECTOR CLEARED",6);
        label(p,42,105,r->state==CRASHED?"A  RETRY":r->state==FINISHED?"A  RIDE AGAIN":"A  NEXT SECTOR",14);
    }
}

int main(void){
    REG16(0x04000000)=0x80;
    REG16(0x04000084)=0x80;
    REG16(0x04000080)=0x2277;
    for(int i=0;i<24;i++)((volatile u16*)0x05000000)[i]=palette[i];
    struct Race race={0};
    set_progress(0);
    int previous=0,back=0;
    for(;;){
        int buttons=(~REG16(0x04000130))&0x3ff;
        tick(&race,buttons&~previous); previous=buttons;
        volatile u16 *page=(volatile u16 *)(back?0x0600a000:0x06000000);
        if(race.state==TITLE) copy_scene(scenes[0],page);
        else render_race(page,&race);
        while(REG16(0x04000006)>=160){}
        while(REG16(0x04000006)<160){}
        REG16(0x04000000)=(u16)(0x404|(back<<4));back^=1;
    }
}
