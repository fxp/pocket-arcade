#include "emulator.h"
#include "store.h"
#include "gallery.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STORE_DIR "/tmp/pocket-arcade-store"
struct item {
    char id[65], title[128];
    unsigned long downloads;
};
static struct item *items;
static size_t total, selected;
static int reload;
static char notice[96];

static bool valid_id(const char *id) {
    size_t n = strlen(id);
    if (!n || n >= sizeof(items->id)) return false;
    for (size_t i = 0; i < n; i++)
        if (!isalnum((unsigned char)id[i]) && id[i] != '-') return false;
    return true;
}
static void request(const char *command, const char *id) {
    char tmp[] = STORE_DIR "/.menu-XXXXXX";
    int fd = mkstemp(tmp);
    if (fd < 0) { strcpy(notice, "STORE SERVICE STARTING"); return; }
    int n = dprintf(fd, "%s%s%s\n", command, id ? " " : "", id ? id : "");
    bool valid = n > 0 && fsync(fd) == 0;
    if (close(fd) < 0) valid = false;
    // Hard-link publishes complete data and never clobbers a pending request.
    if (valid && link(tmp, STORE_DIR "/request") == 0) strcpy(notice, "REQUEST SENT");
    else strcpy(notice, errno == EEXIST ? "PLEASE WAIT" : "REQUEST FAILED");
    unlink(tmp);
}
static void read_catalog(void) {
    FILE *f = fopen(STORE_DIR "/catalog.tsv", "r");
    if (!f) return;
    char selected_id[65] = "";
    if (selected < total) strcpy(selected_id, items[selected].id);
    char *line = NULL;
    size_t capacity = 0, used = 0, allocated = 0;
    struct item *next = NULL;
    while (getline(&line, &capacity, f) > 0) {
        char *title = strchr(line, '\t');
        if (!title) continue;
        *title++ = 0;
        char *count = strchr(title, '\t');
        if (!count) continue;
        *count++ = 0;
        if (!valid_id(line) || strlen(title) >= sizeof(items->title)) continue;
        if (used == allocated) {
            allocated = allocated ? allocated * 2 : 16;
            struct item *grown = realloc(next, allocated * sizeof(*next));
            if (!grown) { free(next); fclose(f); free(line); return; }
            next = grown;
        }
        strcpy(next[used].id, line);
        strcpy(next[used].title, title);
        next[used++].downloads = strtoul(count, NULL, 10);
    }
    free(line);
    fclose(f);
    free(items);
    items = next;
    total = used;
    selected = 0;
    for (size_t i = 0; i < total; i++) if (!strcmp(selected_id, items[i].id)) selected = i;
}

static bool showing_scores;
static unsigned page_offset, rank_count;
static char ranks[50][64], personal[32];
static void read_scores(void) {
    rank_count=0;
    if(selected>=total)return;
    char path[PATH_MAX];
    snprintf(path,sizeof(path),"/data/pocket-arcade/scores/boards/%s",items[selected].id);
    FILE *fp=fopen(path,"r");
    if(fp){
        while(rank_count<50 && fgets(ranks[rank_count],sizeof(ranks[0]),fp)){
            ranks[rank_count][strcspn(ranks[rank_count],"\r\n")]=0;rank_count++;
        }
        fclose(fp);
    }
    unsigned best=0;
    snprintf(path,sizeof(path),"/data/pocket-arcade/scores/best/%s",items[selected].id);
    fp=fopen(path,"r");
    if(fp){if(fscanf(fp,"%u",&best)!=1)best=0;fclose(fp);}
    snprintf(personal,sizeof(personal),"YOUR BEST  %u",best);
}
static void draw_scores(void) {
    gallery_page("scores");
    if(selected<total)gallery_text(21,67,items[selected].title,UI_INK,619);
    for(unsigned i=page_offset;i<rank_count && i<page_offset+5;i++){
        int y=110+52*(int)(i-page_offset);
        gallery_box(20,y,600,46,i==0?0xeacf8c:0xe0e5d9);
        gallery_text(34,y+10,ranks[i],UI_INK,605);
    }
    if(!rank_count)gallery_text(23,140,"暂无缓存成绩",UI_MUTED,618);
    gallery_text(23,388,personal,UI_INK,610);
}
static void draw(void) {
    gallery_page("store");
    char info[96];
    if(total)snprintf(info,sizeof(info),"%zu / %zu    下载  %lu",selected+1,total,items[selected].downloads);
    else snprintf(info,sizeof(info),"商店正在同步");
    gallery_text(20,66,info,UI_INK,620);
    size_t first=selected/6*6;
    for(size_t k=0;k<6 && first+k<total;k++){
        struct item *item=&items[first+k];
        gallery_tile(20+(int)(k%3)*204,99+(int)(k/3)*154,item->id,item->title,"",first+k==selected);
    }
    gallery_text(20,405,notice,UI_MUTED,617);
}

void store_open(void) {
    showing_scores=false;
    request("refresh", NULL);
    reload = 0;
}
bool store_tick(uint16_t pressed, bool home) {
    if(home)return false;
    bool redraw=pressed || reload<=0;
    if(showing_scores){
        if(pressed & (B|SELECT)){showing_scores=false;reload=0;draw();return true;}
        if(reload--<=0){read_scores();reload=30;}
        if((pressed & START) && selected<total)request("scores",items[selected].id);
        if((pressed & DOWN) && page_offset+5<rank_count)page_offset+=5;
        if((pressed & UP) && page_offset>=5)page_offset-=5;
        if(redraw)draw_scores();
        return true;
    }
    if(pressed & B)return false;
    if((pressed & X) && access("/data/pocket-arcade/stock/card-launch",X_OK)==0) {
        if (!open_card_menu()) strcpy(notice,"CARD MENU UNAVAILABLE");
        draw();
        return true;
    }
    if((pressed & SELECT) && selected<total && strcmp(items[selected].id,"tide-tempo")){
        showing_scores=true;page_offset=0;reload=0;
        request("scores",items[selected].id);read_scores();draw_scores();return true;
    }
    if (reload-- <= 0) {
        read_catalog();
        FILE *f = fopen(STORE_DIR "/status", "r");
        if (f) {
            if (fgets(notice, sizeof(notice), f)) notice[strcspn(notice, "\r\n")] = 0;
            fclose(f);
        }
        reload = 30;
    }
    int step=pressed&LEFT?-1:pressed&RIGHT?1:pressed&UP?-3:pressed&DOWN?3:
             pressed&L?-6:pressed&R?6:0;
    if(step && total){
        long pos=(long)selected+step;
        selected=pos<0?0:pos>=(long)total?total-1:(size_t)pos;
    }
    if (pressed & START) request("refresh", NULL);
    if ((pressed & A) && selected < total) request("install", items[selected].id);
    if(redraw)draw();
    return true;
}
