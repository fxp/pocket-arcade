#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <minizip/unzip.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define ROOT "/data/pocket-arcade/stock"
#define TF2 "/tmp/pocket-card-tf2"
#define ARM ROOT "/armhf"
struct game {char card[4], system[24], path[PATH_MAX], suffix[12]; long long size, member;};
struct route {const char *system,*core;};
static const struct route routes[]={
    {"A2600","stella2014"},{"CPS1","fbalpha2012_cps1"},{"CPS2","fbalpha2012_cps2"},
    {"CPS3","fbalpha2012_cps3"},{"DOS","dosbox_pure"},{"EASYRPG","easyrpg"},
    {"FBNEO","fbneo"},{"FC","fceumm"},{"GB","gearboy"},{"GBC","gearboy"},{"GBA","mgba"},
    {"GG","genesis_plus_gx"},{"GW","gw"},{"HBMAME","fbneo"},{"MAME","mame2003_plus"},
    {"MD","genesis_plus_gx"},{"MDCD","picodrive"},{"MSX","bluemsx"},{"NEOGEO","fbalpha2012_neogeo"},
    {"PCE","mednafen_pce_fast"},{"PCECD","mednafen_pce_fast"},{"PICO","fake08"},
    {"PS","pcsx_rearmed"},{"ATOMISWAVE","flycast"},{"DREAMCAST","flycast"},{"NAOMI","flycast"},{"N64","parallel_n64"},{"NDS","desmume2015"},{"PSP","ppsspp"},{"OPENBOR","openbor"},{"SATURN","mednafen_saturn"},{"SEGA32X","picodrive"},{"SFC","snes9x2010"},
    {"SMS","genesis_plus_gx"},{"VARCADE","mame2003_plus"},{"VB","mednafen_vb"},{"WS","mednafen_wswan"}
};
#include "card-ports.h"
static int find_game(const char *id,const char *card,struct game *g){
    FILE *f=fopen(ROOT "/routes.tsv","r"); if(!f)return 20;
    char *line=NULL; size_t cap=0; int result=20;
    while(getline(&line,&cap,f)>0){
        char *s=line,*v[7];
        for(size_t i=0;i<7;i++)v[i]=strsep(&s,"\t\n");
        if(!v[6]||strcmp(id,v[0])||(card&&strcmp(card,v[1])))continue;
        if((strcmp(v[1],"TF1")&&strcmp(v[1],"TF2")) || strncmp(v[6],"Roms/",5) ||
           strstr(v[6],"/../") || strlen(v[2])>=sizeof(g->system) || strlen(v[4])>=sizeof(g->suffix))break;
        strcpy(g->card,v[1]);strcpy(g->system,v[2]);strcpy(g->suffix,v[4]);
        g->size=atoll(v[3]);g->member=atoll(v[5]);
        const char *root=!strcmp(g->card,"TF2")?TF2:"/data/pocket-arcade";
        if(snprintf(g->path,sizeof(g->path),"%s/%s",root,v[6])<(int)sizeof(g->path))result=0;
        break;
    }
    free(line);fclose(f);return result;
}
static bool card_ready(void){
    struct stat card,mounted;
    if(stat("/dev/mmcblk2p1",&card) || !S_ISBLK(card.st_mode))return false;
    if(mkdir(TF2,0700) && errno!=EEXIST)return false;
    if(!stat(TF2,&mounted) && mounted.st_dev==card.st_rdev)return true;
    return mount("/dev/mmcblk2p1",TF2,"vfat",MS_RDONLY|MS_NOSUID|MS_NODEV|MS_NOEXEC,"utf8")==0;
}
static bool prepare_shared_memory(void){
    struct stat dev,shm;
    if(stat("/dev",&dev))return false;
    if(mkdir("/dev/shm",01777) && errno!=EEXIST)return false;
    if(stat("/dev/shm",&shm))return false;
    if(dev.st_dev!=shm.st_dev)return true;
    // Nerves' small devtmpfs cannot back the emulated console's shared pages.
    // Only cover an empty directory on the original devtmpfs.
    DIR *dir=opendir("/dev/shm");if(!dir)return false;
    struct dirent *e;bool empty=true;
    while((e=readdir(dir)))if(strcmp(e->d_name,".") && strcmp(e->d_name,"..")){empty=false;break;}
    closedir(dir);
    if(!empty)return false;
    if(mount("tmpfs","/dev/shm","tmpfs",MS_NOSUID|MS_NODEV,"size=256m,mode=1777")==0)return true;
    return stat("/dev/shm",&shm)==0 && shm.st_dev!=dev.st_dev;
}
static bool extract_member(const struct game *g,const char *path){
    if(g->member<=0 || g->member>256LL*1024*1024)return false;
    unzFile z=unzOpen64(g->path); if(!z)return false;
    bool ok=false;
    for(int rc=unzGoToFirstFile(z);rc==UNZ_OK;rc=unzGoToNextFile(z)){
        unz_file_info64 info;char name[1024]={0};
        if(unzGetCurrentFileInfo64(z,&info,name,sizeof(name),NULL,0,NULL,0)!=UNZ_OK ||
           info.size_filename>=sizeof(name))continue;
        char *ext=strrchr(name,'.');
        if(!ext||strcasecmp(ext,g->suffix)||info.uncompressed_size!=(unsigned long long)g->member)continue;
        if(unzOpenCurrentFile(z)!=UNZ_OK)break;
        FILE *out=fopen(path,"wb"); long long used=0; int n=-1;
        if(out){
            char buf[65536];
            while((n=unzReadCurrentFile(z,buf,sizeof(buf)))>0){
                used+=n;
                if(used>g->member||fwrite(buf,1,n,out)!=(size_t)n)break;
            }
            int written=fclose(out);ok=n==0 && used==g->member && written==0;
        }
        ok=(unzCloseCurrentFile(z)==UNZ_OK) && ok;
        break;
    }
    unzClose(z);return ok;
}
static bool exe_is(pid_t pid,const char *name){
    char proc[64];struct stat actual,reference;
    snprintf(proc,sizeof(proc),"/proc/%ld/exe",(long)pid);
    return stat(proc,&actual)==0 && stat(name,&reference)==0 &&
           actual.st_ino==reference.st_ino && actual.st_dev==reference.st_dev;
}
static pid_t home_player(void){
    DIR *procs=opendir("/proc");if(!procs)return 0;
    struct dirent *item;pid_t result=0;
    while((item=readdir(procs))){
        if(!isdigit((unsigned char)item->d_name[0]))continue;
        pid_t pid=(pid_t)atoi(item->d_name);
        if(exe_is(pid,"/usr/local/bin/pocket-player")){result=pid;break;}
    }
    closedir(procs);return result;
}
// The native home player owns the ALSA stream. Share its aplay input while it is paused.
static void attach_home_audio(pid_t home){
    if(!home)return;
    DIR *procs=opendir("/proc");if(!procs)return;
    struct dirent *entry;
    while((entry=readdir(procs))){
        pid_t pid=(pid_t)atoi(entry->d_name);if(pid<1||!exe_is(pid,"/usr/bin/aplay"))continue;
        char path[64],line[160];snprintf(path,sizeof(path),"/proc/%ld/stat",(long)pid);
        FILE *f=fopen(path,"r");if(!f)continue;
        bool read=fgets(line,sizeof(line),f)!=NULL;fclose(f);
        char state,*after=read?strrchr(line,')'):NULL;int parent=0;
        if(!after||sscanf(after+1," %c %d",&state,&parent)!=2||parent!=home)continue;
        snprintf(path,sizeof(path),"/proc/%ld/fd/0",(long)pid);
        struct stat st;if(stat(path,&st)||!S_ISFIFO(st.st_mode))continue;
        int fd=open(path,O_WRONLY|O_NONBLOCK);
        if(fd>=0){char value[20];snprintf(value,sizeof(value),"%d",fd);setenv("POCKET_CARD_AUDIO_FD",value,1);}
        break;
    }
    closedir(procs);
}
static bool already_stopped(pid_t pid){
    char path[64],line[160];snprintf(path,sizeof(path),"/proc/%ld/status",(long)pid);
    FILE *f=fopen(path,"r");if(!f)return false;
    bool stopped=false;char state;
    while(fgets(line,sizeof(line),f))if(sscanf(line,"State: %c",&state)==1){stopped=(state=='T'||state=='t');break;}
    fclose(f);return stopped;
}
static volatile sig_atomic_t child=0,ending=0;
static void stop_session(int sig){ending=sig;if(child>0)kill(child,SIGTERM);}
static int run(char *const args[],bool check){
    // A game chosen inside card-menu inherits its foreground session.
    bool nested=exe_is(getppid(),ROOT "/card-menu") || exe_is(getppid(),"/usr/local/bin/card-menu");
    int lock=-1;pid_t paused=0,audio_home=0;
    if(!check && !nested){
        lock=open(ROOT "/session.lock",O_RDWR|O_CREAT|O_CLOEXEC,0600);
        if(lock<0||flock(lock,LOCK_EX|LOCK_NB)){if(lock>=0)close(lock);return 24;}
        audio_home=home_player();
        if(audio_home && !already_stopped(audio_home))paused=audio_home;
    }
    signal(SIGINT,stop_session);signal(SIGTERM,stop_session);signal(SIGHUP,stop_session);
    if(paused && kill(paused,SIGSTOP))paused=0;
    pid_t pid=fork();int status=0,rc=1;
    if(pid==0){signal(SIGINT,SIG_DFL);signal(SIGTERM,SIG_DFL);signal(SIGHUP,SIG_DFL);
        if(audio_home)attach_home_audio(audio_home);
        if(check)alarm(50);
        execv(args[0],args);perror("card runtime");_exit(21);}
    if(pid>0){child=pid;if(ending)kill(pid,SIGTERM);
        pid_t waited;do{waited=waitpid(pid,&status,0);}while(waited<0&&errno==EINTR);
        child=0;if(waited>0)rc=WIFEXITED(status)?WEXITSTATUS(status):128+WTERMSIG(status);}
    if(paused && exe_is(paused,"/usr/local/bin/pocket-player"))kill(paused,SIGCONT);
    if(lock>=0)close(lock);
    return rc;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--menu")){char *a[]={access("/usr/local/bin/card-menu",X_OK)?ROOT "/card-menu":"/usr/local/bin/card-menu",NULL};return run(a,false);}
    bool bench=argc>1&&!strcmp(argv[1],"--bench");
    bool check=bench || (argc>1&&!strcmp(argv[1],"--check"));int i=check?2:1;
    if(argc<=i||argc>i+2||strlen(argv[i])!=16||strspn(argv[i],"0123456789abcdef")!=16)return 2;
    char *id=argv[i],*slot=argc>i+1?argv[i+1]:NULL;
    struct game g={0}; if(find_game(id,slot,&g))return 20;
    if(strcmp(g.card,"TF2")==0 && !card_ready())return 20;
    struct stat st;if(stat(g.path,&st)||!S_ISREG(st.st_mode)||st.st_size!=g.size)return 20;
    const char *core=NULL;
    for(size_t n=0;n<sizeof(routes)/sizeof(routes[0]);n++)
        if(!strcmp(g.system,routes[n].system)){core=routes[n].core;break;}
    if(!strcmp(g.system,"PORTS") && !strcmp(g.card,"TF2")){
        for(size_t n=0;n<sizeof(ports)/sizeof(ports[0]);n++)if(!strcmp(id,ports[n].id)){
            core=ports[n].core;snprintf(g.path,sizeof(g.path),TF2 "/Roms/PORTS/%s",ports[n].file);
            if(stat(g.path,&st)||!S_ISREG(st.st_mode))return 20;
            break;
        }
    }
    if(!core){fprintf(stderr,"%s requires a stock runtime adapter\n",g.system);return 22;}
    if((!strcmp(core,"flycast") || !strcmp(core,"ppsspp")) && !prepare_shared_memory())return 22;
    bool system_core=!strcmp(core,"genesis_plus_gx");
    bool extra=!strcmp(core,"picodrive") || !strcmp(core,"desmume2015") || !strcmp(core,"parallel_n64") ||
               !strcmp(core,"mednafen_saturn") || !strcmp(core,"flycast") || !strcmp(core,"mame2003_plus") || !strcmp(core,"ppsspp") || !strcmp(core,"openbor") || !strcmp(core,"sdlpal");
    bool native=system_core || extra;
    char lib[PATH_MAX];snprintf(lib,sizeof(lib),extra?ROOT "/extra64/%s_libretro.so":system_core?"/usr/local/lib/%s_libretro.so":ARM "/cores/%s_libretro.so",core);
    if(access(lib,R_OK)||access(native?ROOT "/card-player-64":ARM "/bin/card-player",R_OK))return 21;
    char dir[]=ROOT "/tmp/play-XXXXXX",temp[PATH_MAX]="";char *content=g.path;
    if(g.member){
        if((mkdir(ROOT "/tmp",0700)&&errno!=EEXIST)||!mkdtemp(dir))return 23;
        snprintf(temp,sizeof(temp),"%s/content%s",dir,g.suffix);
        if(!extract_member(&g,temp)){unlink(temp);rmdir(dir);return 23;}
        content=temp;
    }
    if(check && !strcmp(core,"sdlpal"))setenv("POCKET_CARD_PROBE_BACKGROUND","1",1);
    if(check && !strcmp(core,"ppsspp"))setenv("POCKET_CARD_PROBE_UNTIL_PICTURE","1",1);
    bool stock_bios=access(ROOT "/bios/syscard3.pce",R_OK)==0;
    char *args[16]={ARM "/lib/ld-linux-armhf.so.3","--library-path",ARM "/lib:" ARM "/debian-gl",ARM "/bin/card-player"};
    int p=4;if(native){args[0]=ROOT "/card-player-64";p=1;}
    if(check){args[p++]="--check";args[p++]="--frames";args[p++]=!strcmp(core,"ppsspp")?"9000":!strcmp(core,"sdlpal")?"900":"360";}
    args[p++]="--save-id";args[p++]=id;args[p++]="--system-dir";args[p++]=stock_bios?ROOT "/bios":TF2 "/bios";
    args[p++]=lib;args[p++]=content;args[p]=NULL;
    if(!strcmp(core,"ppsspp")){
        setenv("LD_LIBRARY_PATH",ROOT "/extra64/ppsspp-libs",1);
        args[p-3]=ROOT "/extra64";
    }
    if (bench) {
        // Benchmarks render to the panel and use a separate BIOS/VMU copy.
        const char *perf_system=getenv(!strcmp(core,"ppsspp")?"POCKET_PERF_PSP":"POCKET_PERF_SYSTEM");
        if (!perf_system || !*perf_system || access(perf_system,R_OK)) {
            if(temp[0]){unlink(temp);rmdir(dir);}
            return 2;
        }
        args[p-3]=(char *)perf_system;
        bool arcade=!strcmp(g.system,"NAOMI") || !strcmp(g.system,"ATOMISWAVE") ||
            !strcmp(g.system,"NEOGEO") || !strcmp(g.system,"CPS3") || !strcmp(g.system,"HBMAME") ||
            !strcmp(g.system,"FBNEO") || !strcmp(g.system,"MAME") || !strcmp(g.system,"VARCADE");
        bool passive=!strcmp(g.system,"DOS") || !strcmp(g.system,"PORTS") || !strcmp(g.system,"OPENBOR");
        setenv("POCKET_PERF_INPUT",arcade?"arcade":passive?"passive":"console",0);
        setenv("POCKET_CARD_PERF","1",1);
    }
    fprintf(stderr,"%s %s %s %s\n",g.card,g.system,core,id);
    int result=run(args,check && !bench);
    if(temp[0]){unlink(temp);rmdir(dir);}
    return result;
}
