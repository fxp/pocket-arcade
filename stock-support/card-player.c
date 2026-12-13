#define _XOPEN_SOURCE 700
#include "emulator.h"
#include "retro_player.h"
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <getopt.h>
#include <glob.h>
#include <limits.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

struct display {
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    unsigned bytes, width, height;
    uint8_t *memory;
};
static volatile sig_atomic_t stopped;
static void stop(int sig) { (void)sig; stopped=1; }
static void expire(int sig) {
    (void)sig;
    static const char message[]="card-player: core timed out\n";
    ssize_t ignored=write(STDERR_FILENO,message,sizeof(message)-1);
    (void)ignored;
    _exit(124);
}

// This firmware ships the SoC speed-bin driver as a module. Let the kernel
// select the voltage and frequency for this chip under its thermal limits.
static void enable_cpu_scaling(void) {
    if (access("/sys/devices/system/cpu/cpufreq/policy0/scaling_driver",F_OK)==0) return;
    pid_t pid=fork();
    if (pid==0) {execl("/sbin/modprobe","modprobe","-q","sun50i-cpufreq-nvmem",(char *)NULL);_exit(1);}
    if (pid>0) while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
}
static bool mkdir_path(const char *path) {
    char buf[PATH_MAX];
    struct stat st;
    if (snprintf(buf,sizeof(buf),"%s",path)>=(int)sizeof(buf)) return false;
    for (char *p=buf+1;;p++) {
        if (*p && *p!='/') continue;
        bool last=!*p; *p=0;
        if (mkdir(buf,0700)<0 && (errno!=EEXIST || stat(buf,&st)<0 || !S_ISDIR(st.st_mode))) return false;
        if (last) return true;
        *p='/';
    }
}
static int remove_probe_file(const char *path,const struct stat *st,int kind,struct FTW *walk) {
    (void)st; (void)kind; (void)walk;
    return remove(path);
}
static bool open_display(struct display *d) {
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
    if (fd<0) return false;
    bool ok=ioctl(fd,FBIOGET_FSCREENINFO,&d->fix)==0 && ioctl(fd,FBIOGET_VSCREENINFO,&d->var)==0;
    d->bytes=d->var.bits_per_pixel/8;
    if (!ok || (d->var.bits_per_pixel!=16 && d->var.bits_per_pixel!=32) || !d->var.xres || !d->var.yres ||
        d->var.xres>4096 || d->var.yres>4096 ||
        ((uint64_t)d->var.xoffset+d->var.xres)*d->bytes>d->fix.line_length ||
        ((uint64_t)d->var.yoffset+d->var.yres-1)*d->fix.line_length+
        ((uint64_t)d->var.xoffset+d->var.xres)*d->bytes>d->fix.smem_len) {
        close(fd); return false;
    }
    d->memory=mmap(NULL,d->fix.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    return d->memory!=MAP_FAILED;
}
static bool can_present_to_panel(const struct display *d) {
    return d->var.xres==640 && d->var.yres==480 && !d->var.xoffset && !d->var.yoffset &&
        d->bytes==4 && d->var.red.offset==16 && d->var.green.offset==8 && !d->var.blue.offset;
}
static uint32_t component(unsigned intensity,struct fb_bitfield field) {
    if (!field.length || field.length>8 || field.offset+field.length>32) return 0;
    return (intensity>>(8-field.length))<<field.offset;
}
static void paint(struct display *d,const uint32_t *image,unsigned w,unsigned h) {
    unsigned rot=retro_rotation();
    unsigned rw=(rot&1)?h:w, rh=(rot&1)?w:h;
    double ratio=retro_aspect();
    if (!(ratio>0.02 && ratio<50)) ratio=(double)w/h;
    if (rot&1) ratio=1/ratio;
    unsigned ow=d->var.xres, oh=(unsigned)(ow/ratio+0.5);
    if (oh>d->var.yres) { oh=d->var.yres; ow=(unsigned)(oh*ratio+0.5); }
    if (!ow || !oh || ow>d->var.xres || oh>d->var.yres) return;
    if (d->width!=ow || d->height!=oh) {
        memset(d->memory,0,d->fix.smem_len);
        d->width=ow; d->height=oh;
    }
    unsigned left=d->var.xoffset+(d->var.xres-ow)/2, top=d->var.yoffset+(d->var.yres-oh)/2;
    bool native=d->bytes==4 && d->var.red.offset==16 && d->var.green.offset==8 &&
        d->var.blue.offset==0 && d->var.red.length==8 && d->var.green.length==8 && d->var.blue.length==8;
    static unsigned xmap[4096], last_ow, last_rw;
    if (ow!=last_ow || rw!=last_rw) {
        for (unsigned x=0;x<ow;x++) xmap[x]=x*rw/ow;
        last_ow=ow; last_rw=rw;
    }
    // Reading a scanout buffer to duplicate a row is expensive on the H700.
    // Scale in normal cached memory and only write consecutive bytes to scanout.
    uint32_t scanline[4096];
    for (unsigned y=0;y<oh;) {
        uint8_t *out=(uint8_t *)scanline;
        unsigned sy=y*rh/oh;
        if (native && !rot) {
            const uint32_t *line=image+sy*w;
            if (ow==w) {
                for (unsigned x=0;x<w;x++) scanline[x]=0xff000000|line[x];
            } else if (ow==2*w) {
                for (unsigned x=0;x<w;x++) scanline[2*x]=scanline[2*x+1]=0xff000000|line[x];
            } else {
                for (unsigned x=0;x<ow;x++) scanline[x]=0xff000000|line[xmap[x]];
            }
        } else {
            for (unsigned x=0;x<ow;x++) {
                unsigned sx=xmap[x], offset;
                switch (rot) {
                case 1: offset=sx*w+w-1-sy; break;
                case 2: offset=(h-1-sy)*w+w-1-sx; break;
                case 3: offset=(h-1-sx)*w+sy; break;
                default: offset=sy*w+sx; break;
                }
                uint32_t rgb=image[offset];
                uint32_t pixel=component((rgb>>16)&255,d->var.red)|component((rgb>>8)&255,d->var.green)|
                    component(rgb&255,d->var.blue)|component(255,d->var.transp);
                memcpy(out+x*d->bytes,&pixel,d->bytes);
            }
        }
        do {
            memcpy(d->memory+(top+y)*d->fix.line_length+left*d->bytes,out,ow*d->bytes);
            y++;
        } while (y<oh && y*rh/oh==sy);
    }
}
static bool bit(const uint8_t *bits,unsigned n) {return (bits[n/8]&(1u<<(n%8)))!=0;}
static int16_t axis(int fd,unsigned code) {
    struct input_absinfo a;
    if (ioctl(fd,EVIOCGABS(code),&a)<0 || a.maximum<=a.minimum) return 0;
    int64_t range=(int64_t)a.maximum-a.minimum;
    int64_t centered=2*((int64_t)a.value-a.minimum)-range;
    if (llabs(centered)<=2*(int64_t)a.flat) return 0;
    int64_t normalized=centered*32767/range;
    return normalized<-32767?-32767:normalized>32767?32767:(int16_t)normalized;
}
static int open_pad(void) {
    glob_t paths={0}; int found=-1;
    if (!glob("/dev/input/event*",0,NULL,&paths)) {
        for (size_t i=0;i<paths.gl_pathc;i++) {
            int fd=open(paths.gl_pathv[i],O_RDONLY|O_CLOEXEC);
            if (fd<0) continue;
            uint8_t caps[(KEY_MAX+8)/8]={0};
            if (ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(caps)),caps)>=0 &&
                bit(caps,BTN_DPAD_UP) && bit(caps,BTN_EAST)) {found=fd;break;}
            close(fd);
        }
    }
    globfree(&paths); return found;
}
static bool read_pad(int fd,uint16_t *keys,bool *menu) {
    static const struct {unsigned code;uint16_t key;} map[]={
        {BTN_EAST,A},{BTN_SOUTH,B},{BTN_NORTH,X},{BTN_WEST,Y},{BTN_SELECT,SELECT},{BTN_START,START},
        {BTN_DPAD_UP,UP},{BTN_DPAD_DOWN,DOWN},{BTN_DPAD_LEFT,LEFT},{BTN_DPAD_RIGHT,RIGHT},
        {BTN_TL,L},{BTN_TR,R},{BTN_TL2,L2},{BTN_TR2,R2}
    };
    uint8_t bits[(KEY_MAX+8)/8]={0};
    if (ioctl(fd,EVIOCGKEY(sizeof(bits)),bits)<0) return false;
    for (size_t i=0;i<sizeof(map)/sizeof(map[0]);i++) if (bit(bits,map[i].code)) *keys|=map[i].key;
    *menu=bit(bits,BTN_MODE); retro_card_stick(axis(fd,ABS_X),axis(fd,ABS_Y)); return true;
}
static uint64_t monotonic_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000u + (unsigned long)t.tv_nsec/1000u;
}

static void capture_bench_screen(const struct display *d) {
    const char *path=getenv("POCKET_PERF_PREVIEW");
    if (!path || d->bytes!=4 || d->var.red.offset!=16 || d->var.green.offset!=8 || d->var.blue.offset!=0) return;
    FILE *file=fopen(path,"wb");
    if (!file) return;
    unsigned char row[160*3];
    fprintf(file,"P6\n160 120\n255\n");
    for (unsigned y=0;y<120;y++) {
        const uint8_t *src=d->memory+(d->var.yoffset+y*d->var.yres/120)*d->fix.line_length+d->var.xoffset*4;
        for (unsigned x=0;x<160;x++) {
            const uint8_t *rgb=src+x*d->var.xres/160*4;
            row[3*x]=rgb[2];row[3*x+1]=rgb[1];row[3*x+2]=rgb[0];
        }
        if (fwrite(row,1,sizeof(row),file)!=sizeof(row)) break;
    }
    fclose(file);
}
// Startup/attract-mode throughput, including rendering and the real screen blit.
// This unpaced diagnostic uses temporary saves. Match measurements use play().
static bool benchmark(void) {
    struct display d={0};
    if (!open_display(&d)) return false;
    uint64_t start=monotonic_us(), first=0, begin=0, now=start;
    unsigned runs=0, frames=0, changes=0, w=0, h=0, input_step=0;
    uint32_t last_hash=0;
    uint64_t next_sample=0;
    bool direct=false, finished=false;
    const char *input=getenv("POCKET_PERF_INPUT");
    bool cold_arcade=input && !strcmp(input,"boot-arcade");
    bool dos=input && !strcmp(input,"dos");
    bool coins=cold_arcade || (input && !strcmp(input,"arcade"));
    bool passive=input && !strcmp(input,"passive");
    bool background=getenv("POCKET_CARD_PROBE_BACKGROUND")!=NULL;
    const char *warm_env=getenv("POCKET_PERF_PREROLL");
    unsigned warm=warm_env ? (unsigned)strtoul(warm_env,NULL,10) : 0;
    if (warm>4000) warm=4000;
    unsigned iteration=0;
    while (!stopped && !retro_requested_exit() && now-start<84000000) {
        iteration++;
        retro_discard_video(iteration<warm && (iteration%8)!=0);
        unsigned before=retro_video_count();
        uint16_t keys=0;
        if (first && !begin && !passive && (!cold_arcade || iteration>=1400)) {
            unsigned step=input_step++, pulse=step%180;
            if (dos) {
                // Run the highlighted executable once on the DOSBox Pure startup menu.
                if (step>=55 && step<66) keys=B;
            } else if (coins && pulse<5) keys=SELECT;
            else if (pulse>=30 && pulse<35) keys=START;
            else if (pulse>=65 && pulse<70) keys=B;
        }
        retro_frame(keys,-1);
        if (background) usleep(4000);
        const uint32_t *pic=retro_picture(&w,&h);
        bool callback=pic && retro_video_count()!=before;
        bool sample=callback && now>=next_sample;
        uint32_t hash=2166136261u;
        unsigned contrasting=0;
        if (callback) {
            direct=retro_frame_on_panel();
            if (direct) {d.width=d.var.xres;d.height=d.var.yres;}
            else paint(&d,pic,w,h);
        }
        if (sample) {
            unsigned sw=direct?d.var.xres:w, sh=direct?d.var.yres:h;
            uint32_t initial=0;
            for (size_t i=0;i<(size_t)sw*sh;i+=(size_t)sw*sh/512+1) {
                uint32_t color;
                if (direct) {
                    size_t y=i/sw+d.var.yoffset, x=i%sw+d.var.xoffset;
                    memcpy(&color,d.memory+y*d.fix.line_length+x*4,sizeof(color));
                } else color=pic[i];
                color&=0xffffff;
                if (!i) initial=color;
                contrasting+=(color&0xf8f8f8)!=(initial&0xf8f8f8);
                hash=(hash^color)*16777619u;
            }
            if (contrasting>=6 && !first) {
                first=monotonic_us();
                retro_use_panel(can_present_to_panel(&d));
            }
            next_sample=now+150000;
        }
        now=monotonic_us();
        if (begin) {
            runs++;
            if (callback) frames++;
            if (sample) {changes+=hash!=last_hash; last_hash=hash;}
            if (now-begin>=4000000 && contrasting>=6) {finished=true;break;}
            if (now-begin>=7000000) {begin=0;runs=frames=changes=0;}
        } else if (first && now-first>=1500000 && iteration>=warm+12 && contrasting>=6) {
            begin=now;
            if (sample) last_hash=hash;
        }
    }
    capture_bench_screen(&d);
    munmap(d.memory,d.fix.smem_len);
    bool valid=finished && frames;
    if (!valid) fprintf(stderr,"bench stopped after %u iterations, core_exit=%d, signal=%d, elapsed=%.3f\n",
                        iteration,retro_requested_exit(),(int)stopped,(now-start)/1e6);
    printf("bench valid=%d runs=%u frames=%u changes=%u seconds=%.4f target=%.3f width=%u height=%u panel=%d method=2\n",
        valid,runs,frames,changes,begin?(now-begin)/1e6:0.0,retro_fps(),w,h,direct);
    return valid;
}
static bool probe(unsigned limit) {
    unsigned w=0,h=0,iterations=0,last_callbacks=0;
    bool visible=false;
    bool background=getenv("POCKET_CARD_PROBE_BACKGROUND")!=NULL;
    bool until_picture=getenv("POCKET_CARD_PROBE_UNTIL_PICTURE")!=NULL;
    uint32_t hash=0;
    for (;iterations<limit && !stopped && !retro_requested_exit();iterations++) {
        retro_frame(0,-1);
        if(background)usleep(4000);
        unsigned callbacks=retro_video_count();
        if (callbacks==last_callbacks) continue;
        last_callbacks=callbacks;
        const uint32_t *frame=retro_picture(&w,&h);
        if (!frame) continue;
        uint32_t first=frame[0]&0xffffff;
        hash=2166136261u;
        for (size_t i=0;i<(size_t)w*h;i++) {
            uint32_t pixel=frame[i]&0xffffff;
            if (pixel!=first) visible=true;
            hash=(hash^pixel)*16777619u;
        }
        if (until_picture && visible && last_callbacks>=120) {iterations++;break;}
    }
    const char *capture=getenv("POCKET_CARD_PROBE_PPM");
    const uint32_t *frame=retro_picture(&w,&h);
    if(capture && frame && w && h){
        FILE *f=fopen(capture,"wb");
        if(f){
            fprintf(f,"P6\n%u %u\n255\n",w,h);
            for(size_t i=0;i<(size_t)w*h;i++){
                unsigned char pix[3]={frame[i]>>16,frame[i]>>8,frame[i]};
                if(fwrite(pix,1,3,f)!=3)break;
            }
            fclose(f);
        }
    }
    printf("runs=%u frames=%u width=%u height=%u varied_pixels=%u frame_hash=%08x\n",
        iterations,last_callbacks,w,h,visible,hash);
    return !stopped && last_callbacks && visible;
}
static int inherited_audio(void) {
    const char *value=getenv("POCKET_CARD_AUDIO_FD");
    if (!value || !*value || strspn(value,"0123456789")!=strlen(value)) return -1;
    errno=0;
    unsigned long n=strtoul(value,NULL,10);
    if (errno || n>INT_MAX) return -1;
    int mode=fcntl((int)n,F_GETFL);
    if (mode<0 || (mode&O_ACCMODE)==O_RDONLY) return -1;
    return fcntl((int)n,F_DUPFD_CLOEXEC,3);
}
static bool play(void) {
    struct display d={0};
    if (!open_display(&d)) {fprintf(stderr,"Could not open RG40XXV framebuffer\n");return false;}
    int pad=open_pad();
    if (pad<0) {fprintf(stderr,"Could not open RG40XXV controls\n");munmap(d.memory,d.fix.smem_len);return false;}
    int shared_pcm=inherited_audio();
    FILE *audio=shared_pcm<0?popen("exec /usr/bin/aplay -q -t raw -f S16_LE -c 2 -r 32768","w"):NULL;
    int pcm=shared_pcm>=0?shared_pcm:audio?fileno(audio):-1;
    if (pcm>=0) {
        int flags=fcntl(pcm,F_GETFL);
        if (flags<0 || fcntl(pcm,F_SETFL,flags|O_NONBLOCK)<0) pcm=-1;
    }
    retro_use_panel(can_present_to_panel(&d));
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC,&next);
    bool menu_armed=false, complete=true, first_picture=true;
    while (!stopped && !retro_requested_exit()) {
        uint16_t keys=0; bool menu=false;
        if (!read_pad(pad,&keys,&menu)) {complete=false;break;}
        if (!menu) menu_armed=true;
        if (menu && menu_armed) break;
        unsigned before=retro_video_count(),w,h;
        retro_frame(keys,pcm);
        const uint32_t *frame=retro_picture(&w,&h);
        if (frame && retro_video_count()!=before) {
            if (retro_frame_on_panel()) {d.width=d.var.xres;d.height=d.var.yres;}
            else paint(&d,frame,w,h);
            if (first_picture) {alarm(0);first_picture=false;}
        }
        double fps=retro_fps();
        if (!(fps>=10 && fps<=240)) fps=60;
        next.tv_nsec+=(long)(1000000000.0/fps);
        if(next.tv_nsec>=1000000000L){next.tv_sec++;next.tv_nsec-=1000000000L;}
        struct timespec now; clock_gettime(CLOCK_MONOTONIC,&now);
        if (now.tv_sec>next.tv_sec || (now.tv_sec==next.tv_sec && now.tv_nsec>next.tv_nsec)) next=now;
        clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&next,NULL);
    }
    if (shared_pcm>=0) close(shared_pcm);
    if (audio) pclose(audio);
    close(pad); munmap(d.memory,d.fix.smem_len);
    return complete;
}
static int usage(void) {
    fprintf(stderr,"Usage: card-player [--check] [--frames 1..36000] [--save-id ID] [--save-dir DIR] [--system-dir DIR] CORE.so CONTENT\n");
    return 2;
}
int main(int argc,char **argv) {
    const struct option options[]={{"check",no_argument,NULL,'c'},{"frames",required_argument,NULL,'f'},
        {"save-id",required_argument,NULL,'i'},{"save-dir",required_argument,NULL,'s'},
        {"system-dir",required_argument,NULL,'b'},{0,0,0,0}};
    const char *base="/data/pocket-arcade/card-saves", *bios="/data/pocket-arcade/stock/bios", *id=NULL;
    unsigned frames=120; bool check=false; int opt;
    while ((opt=getopt_long(argc,argv,"",options,NULL))!=-1) {
        switch(opt) {
        case 'c': check=true; break;
        case 'f': {
            char *end;
            unsigned long n=strtoul(optarg,&end,10);
            if (*end || !n || n>36000) return usage();
            frames=(unsigned)n;break;
        }
        case 'i': id=optarg;break;
        case 's': base=optarg;break;
        case 'b': bios=optarg;break;
        default: return usage();
        }
    }
    if (argc-optind!=2) return usage();
    char library[PATH_MAX],content[PATH_MAX],saves[PATH_MAX],temp[]="/tmp/card-player-XXXXXX";
    if (!realpath(argv[optind],library) || !realpath(argv[optind+1],content)) {perror("core/content");return 2;}
    if (!id) id=strrchr(content,'/')+1;
    if (!*base || !*id || id[0]=='.' || strlen(id)>NAME_MAX-8 || strchr(id,'/')) return usage();
    signal(SIGPIPE,SIG_IGN);signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGALRM,expire);
    pid_t check_worker=-1;
    if (check) {
        if (!mkdtemp(temp)) {perror("probe directory");return 1;}
        snprintf(saves,sizeof(saves),"%s",temp);
        // The parent owns the temporary files even when an OEM core crashes or times out.
        check_worker=fork();
        if (check_worker<0) {perror("probe process");rmdir(temp);return 1;}
        if (check_worker>0) {
            int status=0;
            struct timespec begin,now,interval={0,50000000};
            bool timed_out=false;
            clock_gettime(CLOCK_MONOTONIC,&begin);
            for (;;) {
                pid_t result=waitpid(check_worker,&status,WNOHANG);
                if (result==check_worker) break;
                if (result<0 && errno!=EINTR) {status=1<<8;break;}
                clock_gettime(CLOCK_MONOTONIC,&now);
                int timeout=getenv("POCKET_CARD_PERF")?95:45;
                timed_out=now.tv_sec-begin.tv_sec>timeout ||
                    (now.tv_sec-begin.tv_sec==timeout && now.tv_nsec>=begin.tv_nsec);
                if (stopped || timed_out) {
                    kill(check_worker,SIGKILL);
                    while (waitpid(check_worker,&status,0)<0 && errno==EINTR) {}
                    break;
                }
                nanosleep(&interval,NULL);
            }
            nftw(temp,remove_probe_file,8,FTW_DEPTH|FTW_PHYS);
            if (timed_out) {fprintf(stderr,"card-player: probe timed out\n");return 124;}
            return WIFEXITED(status)?WEXITSTATUS(status):128+WTERMSIG(status);
        }
    } else {
        if (snprintf(saves,sizeof(saves),"%s/%s",base,id)>=(int)sizeof(saves) || !mkdir_path(saves)) {
            perror("save directory");return 1;
        }
    }
    if (!check) alarm(18);
    enable_cpu_scaling();
    bool loaded=retro_open_card(library,content,bios,saves,id,!check);
    bool ok=loaded && (check ? (getenv("POCKET_CARD_PERF") ? benchmark() : probe(frames)) : play());
    if (loaded) retro_close(); else fprintf(stderr,"Core could not load %s\n",content);
    alarm(0);
    return ok?0:1;
}
