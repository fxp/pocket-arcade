#include <gb/gb.h>
#include <stdint.h>
#include <string.h>
#include "build/story.h"
#include "build/art.h"

enum { INTRO, FIELD, EVENT, DECISION, AFTER, ENDING, FINISHED };
enum { TITLE, MAP, READING, ENCOUNTER, PICK, JOURNAL, END_SCREEN, ERASE };
enum { STORY, HELP, ENTRY };
typedef struct {
    uint8_t chapter, stage, phase, page, position, decisions;
} Journey;

static Journey journey;
static uint8_t screen_mode, book, book_page, reason, guide, choice, radar=1;
static uint8_t has_save, generation, slot, gauge, pulse_ticks, bonds, flash, gauge_dir, error_note;
static uint8_t redraw, motion_wait;
static volatile uint8_t *const sram = (volatile uint8_t *)0xa000;

static uint8_t chapter_doc(uint8_t key) {
    return CHAPTER_BASE + FIELDS*journey.chapter + key;
}
static uint8_t friends(void) {
    if (journey.phase >= ENDING) return 16;
    return 2*journey.chapter + (journey.stage>=2) + (journey.stage>=4);
}
static uint8_t ending_doc(void) {
    uint8_t n=0, bits=journey.decisions;
    while (bits) { n+=bits&1; bits>>=1; }
    return n==4 ? D_ENDING2 : n>4 ? D_ENDING1 : D_ENDING0;
}
static uint8_t event_doc(void) {
    static const uint8_t events[]={K_CLUE1,K_JOIN1,K_CLUE2,K_JOIN2,K_QUESTION};
    switch (journey.phase) {
        case INTRO: return chapter_doc(K_INTRO);
        case AFTER: return chapter_doc(journey.decisions & (1u<<journey.chapter) ? K_AFTER1 : K_AFTER0);
        case ENDING: return ending_doc();
        default: return chapter_doc(events[journey.stage]);
    }
}

/* Two journal records. Write the marker last, so an interrupted update leaves a valid predecessor. */
static uint8_t checksum(const uint8_t *data) {
    uint8_t crc=0x83;
    for (uint8_t i=0;i<8;i++) {
        crc^=data[i];
        for (uint8_t bit=0;bit<8;bit++) crc=(crc&0x80) ? (crc<<1)^0x07 : crc<<1;
    }
    return crc;
}
static uint8_t get_record(uint8_t id,uint8_t *data) {
    volatile uint8_t *p=sram+16*id;
    if (p[0]!=0xA7) return 0;
    for (uint8_t i=0;i<8;i++) data[i]=p[1+i];
    return data[0]==1 && checksum(data)==p[9] && data[2]<8 && data[3]<5 &&
           data[4]<=FINISHED && data[6]<60;
}
static void load_game(void) {
    uint8_t a[8],b[8];
    ENABLE_RAM;
    uint8_t va=get_record(0,a), vb=get_record(1,b);
    DISABLE_RAM;
    if (!(va||vb)) return;
    slot=vb && (!va || (uint8_t)(b[1]-a[1])<128);
    const uint8_t *r=slot?b:a;
    generation=r[1];
    memcpy(&journey,r+2,sizeof(journey));
    has_save=1;
}
static void save_game(void) {
    uint8_t data[8]={1,++generation};
    memcpy(data+2,&journey,sizeof(journey));
    slot^=1;
    ENABLE_RAM;
    volatile uint8_t *p=sram+16*slot;
    p[0]=0;
    for (uint8_t i=0;i<8;i++) p[1+i]=data[i];
    p[9]=checksum(data);
    p[0]=0xA7;
    DISABLE_RAM;
    has_save=1;
}

static void label(uint8_t x,uint8_t y,const char *s) {
    while (*s && x<20) {
        char c=*s++;
        uint8_t t=c>='A'&&c<='Z'?c-'A'+10:c>='0'&&c<='9'?c-'0':c=='/'?36:37;
        set_bkg_tile_xy(x++,y,t);
    }
}
static void digits(uint8_t x,uint8_t y,uint8_t v) {
    set_bkg_tile_xy(x,y,v/10);set_bkg_tile_xy(x+1,y,v%10);
}
static void tone(uint16_t hz) {
    NR21_REG=0x82; NR22_REG=0x82; NR23_REG=hz; NR24_REG=0x80|(hz>>8);
}
static void start_screen(void) {
    DISPLAY_OFF;
    fill_bkg_rect(0,0,20,18,37);
}
static void end_screen(void) { SHOW_BKG; DISPLAY_ON; }
static void matrix(uint8_t x,uint8_t y,uint8_t first,uint8_t side) {
    for (uint8_t j=0;j<side;j++) for (uint8_t i=0;i<side;i++)
        set_bkg_tile_xy(x+i,y+j,first+j*side+i);
}
static void glyph(uint8_t x,uint8_t y,uint8_t first,uint16_t code) {
    uint8_t section=code>>9;
    SWITCH_ROM(FONT_BANK+section);
    const uint8_t *src=fonts[section]+((code&511u)<<5);
    /* All text layouts are drawn with LCD off. Duplicate each inverted font row
       into the two DMG bitplanes for white letters on the dark page. */
    for (uint8_t i=0;i<4;i++) {
        uint8_t tile=first+i;
        volatile uint8_t *v=(volatile uint8_t *)((tile<128?0x9000u:0x8000u)+((uint16_t)tile<<4));
        for (uint8_t j=0;j<8;j++) {
            uint8_t row=~*src++;
            *v++=row;*v++=row;
        }
        ((volatile uint8_t *)0x9800)[((uint16_t)(y+i/2)<<5)+x+(i&1)]=tile;
    }
}
static void text_line(uint8_t id,uint8_t x,uint8_t y,uint8_t base,uint16_t offset,uint8_t count) {
    const Doc *d=&docs[id];
    for (uint8_t i=0;i<count;i++) {
        SWITCH_ROM(d->bank);
        uint16_t code=d->text[offset+i];
        glyph(x+2*i,y,base+4*i,code);
    }
}
static void title_line(uint8_t id,uint8_t x,uint8_t y,uint8_t base) {
    text_line(id,x,y,base,0,docs[id].length>9?9:docs[id].length);
}
static void title_screen(void) {
    start_screen();
    label(1,0,"MIST ATLAS");
    SWITCH_ROM(10);
    set_bkg_data(40,COAST_TILES,coast);
    set_bkg_tiles(0,2,20,8,coastmap);
    title_line(D_TITLE,6,11,200);
    title_line(D_SUBTITLE,3,13,218);
    label(2,16,has_save?"A CONTINUE":"A BEGIN");
    if (has_save) label(2,17,"SELECT NEW JOURNEY");
    end_screen();
}

static void read_doc(uint8_t id,uint8_t why,uint8_t page) {
    book=id; reason=why; book_page=page<docs[id].pages?page:0; screen_mode=READING; redraw=1;
}
static void read_screen(void) {
    start_screen();
    label(1,0,reason==ENTRY?"FIELD NOTES":reason==HELP?"FIELD GUIDE":"TIDE LOG");
    if (reason==STORY) digits(17,0,journey.chapter+1);
    for (uint8_t r=0;r<6;r++) text_line(book,1,2+r*2,40+r*36,book_page*54u+r*9,9);
    label(1,15,"A NEXT     B PREV");
    digits(1,17,book_page+1);label(3,17,"/");digits(4,17,docs[book].pages);
    end_screen();
}
static uint8_t target(void) { return points[journey.chapter][1+journey.stage]; }
static uint8_t distance(uint8_t a,uint8_t b) {
    uint8_t x=a%10,y=a/10,u=b%10,v=b/10;
    return (x>u?x-u:u-x)+(y>v?y-v:v-y);
}
static void block(uint8_t cell,uint8_t kind) { matrix((cell%10)*2,3+(cell/10)*2,40+4*kind,2); }
static uint8_t visible_kind(uint8_t p) {
    if (p==journey.position) return 10;
    if (p==target() && (radar || distance(p,journey.position)<=2))
        return journey.stage==4?9:(journey.stage&1)?8:7;
    return land[journey.chapter][p];
}
static void tracker(void) {
    uint8_t p=journey.position,t=target(),dist=distance(p,t);
    label(0,15,"                    ");
    if (dist<=1) label(0,15,"A INSPECT");
    else if (radar) {
        label(0,15,"TRACE");
        label(6,15,t/10<p/10?"N":t/10>p/10?"S":" ");
        label(7,15,t%10<p%10?"W":t%10>p%10?"E":" ");
        digits(9,15,dist);
    } else label(0,15,"B TRACK");
    label(11,15,"START LOG");
}
static void map_screen(void) {
    start_screen();
    title_line(chapter_doc(K_PLACE),0,0,90);
    label(13,0,"CH");digits(16,0,journey.chapter+1);
    SWITCH_ROM(10);
    set_bkg_data(40,44,blocks);
    for (uint8_t i=0;i<60;i++) block(i,visible_kind(i));
    uint8_t goal=journey.stage==4?D_TOWER:journey.stage&1?D_TRACK:D_CLUE;
    title_line(goal,0,16,130);
    if (journey.stage&1) title_line(chapter_doc(journey.stage==1?K_SPECIES0:K_SPECIES1),10,16,156);
    tracker();
    end_screen();
}
static void move(uint8_t key) {
    uint8_t p=journey.position,n=p;
    if ((key&J_LEFT)&&p%10) n--;
    else if ((key&J_RIGHT)&&p%10<9) n++;
    else if ((key&J_UP)&&p>=10) n-=10;
    else if ((key&J_DOWN)&&p<50) n+=10;
    uint8_t k=land[journey.chapter][n];
    if (n==p || k==2 || k==3 || k==4 || k==6) return;
    journey.position=n;
    block(p,visible_kind(p));block(target(),visible_kind(target()));block(n,10);
    tracker();save_game();
}
static uint8_t beast_index(void) { return journey.chapter*2+(journey.stage==3); }
static void portrait(uint8_t index) {
    SWITCH_ROM(10);
    set_bkg_data(40,36,beasts+(uint16_t)index*576);
    matrix(7,3,40,6);
}
static uint8_t band(void) { return 2+(beast_index()*3+bonds*5)%10; }
static uint8_t required(void) { return journey.chapter>=5?3:2; }
static void meter(void) {
    uint8_t left=band();
    for (uint8_t i=0;i<16;i++) set_bkg_tile_xy(2+i,11,i==gauge?39:i>=left&&i<left+4?38:37);
    digits(2,15,bonds);label(4,15,"/");digits(5,15,required());
}
static void meet_screen(void) {
    start_screen();
    title_line(chapter_doc(journey.stage==1?K_SPECIES0:K_SPECIES1),1,0,90);
    portrait(beast_index());
    label(2,10,"SIGNAL");
    title_line(flash?(error_note?D_MISS:D_HIT):D_MEET,1,13,130);
    label(10,16,"B RETREAT");
    meter();end_screen();
}
static void meet_step(uint8_t key) {
    if (key&J_B) {screen_mode=MAP;redraw=1;return;}
    if (key&J_A) {
        if (gauge>=band() && gauge<band()+4) {
            tone(1640+bonds*110); bonds++;
            if (bonds>=required()) {
                journey.phase=EVENT;journey.page=0;save_game();
                read_doc(event_doc(),STORY,0);return;
            }
            error_note=0;
        } else { error_note=1;tone(1050); }
        flash=36;
        redraw=1;
    }
    if (flash && !--flash) redraw=1;
    if (++pulse_ticks >= (uint8_t)(4-(beast_index()%3))) {
        pulse_ticks=0;
        if (!gauge) gauge_dir=1;
        if (gauge==15) gauge_dir=0;
        gauge=gauge_dir?gauge+1:gauge-1;
        meter();
    }
}
static void choice_screen(void) {
    start_screen();
    title_line(D_CHOOSE,1,2,80);
    title_line(chapter_doc(K_OPTION0),2,7,120);
    title_line(chapter_doc(K_OPTION1),2,11,160);
    set_bkg_tile_xy(0,choice?11:7,33);
    label(1,16,"UP DOWN   A CHOOSE");
    end_screen();
}
static void journal_screen(void) {
    start_screen();
    title_line(D_LIBRARY,1,0,80);
    if (friends()) {
        portrait(guide);
        uint8_t id=CHAPTER_BASE+FIELDS*(guide/2)+(guide%2?K_SPECIES1:K_SPECIES0);
        title_line(id,1,10,110);
        digits(1,13,guide+1);label(3,13,"/");digits(4,13,friends());
        label(1,15,"LEFT RIGHT   A READ");
    } else label(1,9,"NO RECORDS YET");
    label(1,17,"B RETURN");
    end_screen();
}
static void finish_screen(void) {
    start_screen();
    title_line(D_TITLE,1,2,100);title_line(chapter_doc(K_PLACE),1,5,135);
    label(1,9,"TIDE LOG COMPLETE");label(1,11,"16/16 COMPANIONS");
    label(1,14,"A READ EPILOGUE");label(1,16,"START FIELD NOTES");
    end_screen();
}
static void restore(void) {
    screen_mode=MAP;redraw=1;
    if (journey.phase==DECISION) {screen_mode=PICK;choice=0;}
    else if (journey.phase==FINISHED) screen_mode=END_SCREEN;
    else if (journey.phase!=FIELD) read_doc(event_doc(),STORY,journey.page);
}
static void new_game(void) {
    memset(&journey,0,sizeof(journey));
    save_game(); restore();
}
static void finish_reading(void) {
    if (reason==HELP) {screen_mode=MAP;redraw=1;return;}
    if (reason==ENTRY) {screen_mode=JOURNAL;redraw=1;return;}
    journey.page=0;
    switch (journey.phase) {
        case INTRO: journey.phase=FIELD; break;
        case EVENT:
            if (journey.stage==4) journey.phase=DECISION;
            else {journey.stage++;journey.phase=FIELD;}
            break;
        case AFTER:
            if (journey.chapter==7) journey.phase=ENDING;
            else {
                journey.chapter++;journey.stage=0;journey.phase=INTRO;
                journey.position=points[journey.chapter][0];
            } break;
        case ENDING: journey.phase=FINISHED; break;
        default: break;
    }
    save_game();restore();
}
static void advance_page(uint8_t key) {
    if ((key&J_B) && book_page) book_page--;
    else if (key&J_A) {
        if (book_page+1>=docs[book].pages) {finish_reading();return;}
        book_page++;
    } else if ((key&J_B) && reason!=STORY) {finish_reading();return;}
    else return;
    if (reason==STORY) {journey.page=book_page;save_game();}
    redraw=1;
}
static void on_map(uint8_t key,uint8_t held) {
    if (key&J_START) {guide=friends()?friends()-1:0;screen_mode=JOURNAL;redraw=1;return;}
    if (key&J_SELECT) {read_doc(D_HELP,HELP,0);return;}
    if (key&J_B) {radar^=1;block(target(),visible_kind(target()));tracker();return;}
    if ((key&J_A) && distance(journey.position,target())<=1) {
        if (journey.stage&1) {
            gauge=pulse_ticks=bonds=flash=0;gauge_dir=1;screen_mode=ENCOUNTER;redraw=1;
        } else {
            journey.phase=EVENT;journey.page=0;save_game();read_doc(event_doc(),STORY,0);
        }return;
    }
    if (!(held&15)) motion_wait=0;
    else if ((key&15)||!motion_wait) {move(held);motion_wait=8;}
    else motion_wait--;
}
static void handle(uint8_t key,uint8_t held) {
    switch (screen_mode) {
    case TITLE:
        if (has_save && (key&J_SELECT)) {screen_mode=ERASE;redraw=1;}
        else if (key&(J_A|J_START)) {if (has_save) restore();else new_game();} break;
    case ERASE:
        if (key&J_B) {screen_mode=TITLE;redraw=1;} else if (key&J_A) new_game(); break;
    case MAP: on_map(key,held);break;
    case READING: advance_page(key);break;
    case ENCOUNTER: meet_step(key);break;
    case PICK:
        if (key&(J_UP|J_DOWN)) {choice^=1;redraw=1;}
        else if (key&J_A) {
            if (choice) journey.decisions|=1u<<journey.chapter;
            journey.phase=AFTER;journey.page=0;save_game();restore();
        }break;
    case JOURNAL:
        if (key&(J_B|J_START)) restore();
        else if ((key&J_LEFT)&&guide) {guide--;redraw=1;}
        else if ((key&J_RIGHT)&&guide+1<friends()) {guide++;redraw=1;}
        else if (key&J_A) {
            uint8_t id=friends()?CHAPTER_BASE+FIELDS*(guide/2)+(guide%2?K_NOTE1:K_NOTE0):D_EMPTY;
            read_doc(id,ENTRY,0);
        }break;
    case END_SCREEN:
        if (key&J_START) {guide=15;screen_mode=JOURNAL;redraw=1;}
        else if (key&J_A) {read_doc(ending_doc(),STORY,0);}break;
    }
}
void main(void) {
    uint8_t prev=0;
    DISPLAY_OFF;
    BGP_REG=0xe4; NR52_REG=0x80;NR50_REG=0x77;NR51_REG=0x22;
    SWITCH_ROM(10);set_bkg_data(0,40,letters);
    set_1bpp_colors(DMG_WHITE,DMG_BLACK);
    SHOW_BKG;DISPLAY_ON;
    load_game();redraw=1;
    for (;;) {
        vsync();
        if (redraw) {
            redraw=0;
            switch (screen_mode) {
                case TITLE:title_screen();break; case MAP:map_screen();break;
                case READING:read_screen();break;case ENCOUNTER:meet_screen();break;
                case PICK:choice_screen();break;case JOURNAL:journal_screen();break;
                case END_SCREEN:finish_screen();break;
                case ERASE:start_screen();title_line(D_NEWRUN,1,3,100);title_line(D_PROMPTER,1,8,140);end_screen();break;
            }
        }
        uint8_t held=joypad();
        handle(held&~prev,held);prev=held;
    }
}
