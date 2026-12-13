#include "library.h"
#include "store.h"
#include "platform.h"
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "gallery.h"

struct entry {
    char name[NAME_MAX+1];
    enum platform_id platform;
};
static struct entry *games;
static int count, selected, refresh;
static char folders[PLATFORM_COUNT][PATH_MAX];
static uint16_t previous;
static bool running, failed, store, card_menu, grid;
static int shortcut = -1;
static bool changed, wait_for_release;

bool open_card_menu(void) {
    const char *launch="/usr/local/bin/card-launch";
    if(access(launch,X_OK))launch="/data/pocket-arcade/stock/card-launch";
    if (access(launch,X_OK)) return false;
    pid_t pid=fork();
    if (pid==0) { execl(launch,launch,"--menu",(char *)NULL); _exit(127); }
    if (pid<0) return false;
    int status;
    while (waitpid(pid,&status,0)<0) if (errno!=EINTR) return false;
    wait_for_release=true;
    return WIFEXITED(status) && WEXITSTATUS(status)==0;
}

static int by_name(const void *left,const void *right) {
    const struct entry *a=left, *b=right;
    return strcasecmp(a->name,b->name);
}
static void free_list(void) {
    free(games);
    games=NULL;
    count=0;
}
static bool scan_games(void) {
    struct entry *list=NULL;
    int used=0, capacity=0;
    bool readable=false;
    for (enum platform_id id=GB; id<PLATFORM_COUNT; ++id) {
        DIR *dir=folders[id][0]?opendir(folders[id]):NULL;
        if (!dir) continue;
        readable=true;
        struct dirent *item;
        while ((item=readdir(dir))) {
            if (item->d_name[0]=='.' || platform_for(item->d_name)!=id ||
                (item->d_type!=DT_UNKNOWN && item->d_type!=DT_REG)) continue;
            if (used==capacity) {
                capacity=capacity?capacity*2:16;
                struct entry *more=realloc(list,(size_t)capacity*sizeof(*list));
                if (!more) { closedir(dir); free(list); return false; }
                list=more;
            }
            snprintf(list[used].name,sizeof(list[used].name),"%s",item->d_name);
            list[used++].platform=id;
        }
        closedir(dir);
    }
    if (!readable) { free(list); return false; }
    if (used>1) qsort(list,used,sizeof(*list),by_name);
    card_menu=access("/data/pocket-arcade/stock/card-launch",X_OK)==0;
    int next=0;
    bool first_scan=games==NULL;
    for(int i=0;i<used;i++) {
        if(first_scan && !strcasecmp(list[i].name,"MistAtlas.gb"))next=i;
        if(!first_scan && selected<count && !strcmp(games[selected].name,list[i].name))next=i;
    }
    if(used!=count || next!=selected)changed=true;
    for(int i=0;!changed && i<count && i<used;i++)
        if(strcmp(list[i].name,games[i].name))changed=true;
    free(games);
    games=list; count=used; selected=next;
    return true;
}
static void draw_menu(void) {
    char label[96];
    if(grid){
        gallery_page("local");
        snprintf(label,sizeof(label),"已安装  %d",count);
        gallery_text(20,65,label,UI_MUTED,400);
        snprintf(label,sizeof(label),"%d / %d",count?selected/6+1:0,(count+5)/6);
        gallery_text(558,65,label,UI_MUTED,630);
        int first=selected/6*6;
        for(int k=0;k<6 && first+k<count;k++){
            struct entry *game=&games[first+k];
            gallery_tile(20+(k%3)*204,100+(k/3)*163,gallery_game_id(game->name),
                game->name,platforms[game->platform].label,first+k==selected);
        }
        if(!count)gallery_text(22,192,"暂无游戏   通过 USB 安装",UI_INK,620);
    }else{
        gallery_page("home");
        const char *id=count?gallery_game_id(games[selected].name):NULL;
        gallery_sprite("hero",id,0,55);
        if(!id){
            gallery_text(24,136,count?games[selected].name:"通过 USB 安装游戏",0xfff3d5,615);
            if(count)gallery_text(24,179,platforms[games[selected].platform].label,0xbddbc9,580);
        }
        snprintf(label,sizeof(label),"%02d / %02d",count?selected+1:0,count);
        gallery_box(535,248,93,30,0x162b38);
        gallery_text(544,252,label,0xffe5a0,627);
        if(shortcut<0)gallery_box(0,289,640,4,0xe9ad55);
        gallery_text(20,299,"游戏入口",UI_INK,400);
        for(int i=0;i<3;i++){
            snprintf(label,sizeof(label),"%d/%d",i,i==shortcut);
            gallery_sprite("nav",label,20+i*204,333);
        }
    }
    if(failed){
        gallery_box(16,402,608,32,0x753f33);
        gallery_text(25,406,"无法启动",0xfff3d5,615);
    }
    changed=false;
}
bool library_open(const char *directory) {
    memset(folders,0,sizeof(folders));
    if (strlen(directory)>=PATH_MAX) return false;
    strcpy(folders[GB],directory);
    const char *slash=strrchr(directory,'/');
    if (slash && !strcmp(slash+1,"GB"))
        for (int i=FC;i<PLATFORM_COUNT;i++) {
            int n=snprintf(folders[i],PATH_MAX,"%.*s/%s",(int)(slash-directory),
                           directory,platforms[i].directory);
            if (n>=PATH_MAX) return false;
        }
    if (!gallery_load() || !scan_games()) return false;
    draw_menu();
    return true;
}
bool library_tick(uint16_t held, bool home, int pcm_fd) {
    if(wait_for_release){
        // B and Menu close the child. An unrelated held shoulder must not
        // prevent the parent from accepting input once those keys are up.
        if(!(held&B) && !home)wait_for_release=false;
        held &= (uint16_t)~B;home=false;
    }
    uint16_t pressed = held & ~previous;
    previous = held;
    if (store) {
        store=store_tick(pressed,home);
        if(!store){refresh=0;draw_menu();}
        return false;
    }
    if(running && !home && game_frame(held,pcm_fd))return true;
    if(running){
        game_close();running=false;failed=!home;refresh=0;changed=true;
    }
    if(refresh--<=0){scan_games();refresh=60;}
    if(pressed){changed=true;failed=false;}
    bool play=false;
    if(grid){
        int step=pressed&LEFT?-1:pressed&RIGHT?1:pressed&UP?-3:pressed&DOWN?3:
                 pressed&L?-6:pressed&R?6:0;
        selected+=step;
        if(selected>=count)selected=count-1;
        if(selected<0)selected=0;
        if(pressed&B){grid=false;changed=true;}
        else if(pressed&(A|START))play=count>0;
    }else{
        if(pressed&UP)shortcut=-1;
        else if((pressed&DOWN) && shortcut<0)shortcut=0;
        int step=pressed&LEFT?-1:pressed&RIGHT?1:0;
        if(shortcut>=0)shortcut=(shortcut+step+3)%3;
        else if(count)selected=(selected+step+count)%count;
        if((pressed&(A|START)) && !home){
            if(shortcut==0)grid=true;
            else if(shortcut==1)failed=!card_menu || !open_card_menu();
            else if(shortcut==2){store=true;store_open();store_tick(0,false);return false;}
            else play=count>0;
        }
    }
    if(play){
        char path[PATH_MAX];
        int n=snprintf(path,sizeof(path),"%s/%s",folders[games[selected].platform],games[selected].name);
        running=n>0 && n<(int)sizeof(path) && game_open(path);
        failed=!running;
    }
    if(!running && changed)draw_menu();
    return running;
}

void library_close(void) {
    game_close();
    free_list();
}
