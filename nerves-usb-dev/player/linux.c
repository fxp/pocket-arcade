#include "library.h"
#include "gallery.h"
#include "retro_player.h"
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

struct display {
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    uint8_t *memory;
    uint32_t palette[4];
    int pixel_bytes, scale, left, top;
};

static uint32_t component(uint32_t intensity, struct fb_bitfield field) {
    if (field.length == 0 || field.length > 8 || field.offset + field.length > 32) return 0;
    return (intensity >> (8 - field.length)) << field.offset;
}

static bool open_display(struct display *d) {
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = ioctl(fd, FBIOGET_VSCREENINFO, &d->var) == 0 &&
              ioctl(fd, FBIOGET_FSCREENINFO, &d->fix) == 0;
    if (!ok || (d->var.bits_per_pixel != 32 && d->var.bits_per_pixel != 16) ||
        d->var.xres < WIDTH || d->var.yres < HEIGHT) {
        close(fd);
        return false;
    }
    d->pixel_bytes = d->var.bits_per_pixel / 8;
    unsigned sx = d->var.xres / WIDTH, sy = d->var.yres / HEIGHT;
    d->scale = sx < sy ? sx : sy;
    d->left = d->var.xoffset + (d->var.xres - WIDTH * d->scale)/2;
    d->top = d->var.yoffset + (d->var.yres - HEIGHT * d->scale)/2;
    size_t end = (size_t)(d->top + HEIGHT * d->scale - 1) * d->fix.line_length +
                 (size_t)(d->left + WIDTH * d->scale) * d->pixel_bytes;
    if (end > d->fix.smem_len) { close(fd); return false; }
    d->memory = mmap(NULL, d->fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (d->memory == MAP_FAILED) return false;
    const uint32_t colors[] = {0xe6f0ca, 0x9fbb82, 0x536c59, 0x182c30};
    for (int i = 0; i < 4; i++) {
        uint32_t c = colors[i];
        d->palette[i] = component(c >> 16, d->var.red) |
                        component((c >> 8) & 255, d->var.green) |
                        component(c & 255, d->var.blue) | component(255, d->var.transp);
    }
    memset(d->memory, 0, d->fix.smem_len);
    return true;
}

static void paint_menu(const struct display *d) {
    if(d->var.xres<640 || d->var.yres<480)return;
    unsigned left=d->var.xoffset+(d->var.xres-640)/2;
    unsigned top=d->var.yoffset+(d->var.yres-480)/2;
    if((size_t)(top+479)*d->fix.line_length+(left+640)*d->pixel_bytes>d->fix.smem_len)return;
    bool direct=d->pixel_bytes==4 && d->var.red.offset==16 && d->var.green.offset==8 &&
        d->var.blue.offset==0 && d->var.red.length==8 && d->var.green.length==8 && d->var.blue.length==8;
    for(int y=0;y<480;y++){
        uint8_t *row=d->memory+(top+y)*d->fix.line_length+left*d->pixel_bytes;
        if(direct){memcpy(row,gallery_image[y],640*4);continue;}
        for(int x=0;x<640;x++){
            uint32_t v=gallery_image[y][x];
            uint32_t c=component((v>>16)&255,d->var.red)|component((v>>8)&255,d->var.green)|
                component(v&255,d->var.blue)|component(255,d->var.transp);
            memcpy(row+x*d->pixel_bytes,&c,d->pixel_bytes);
        }
    }
}

static void paint(const struct display *d) {
    static bool had_retro;
    unsigned w,h;
    const uint32_t *frame=retro_picture(&w,&h);
    if(frame){
        if(!had_retro)memset(d->memory,0,d->fix.smem_len);
        had_retro=true;
        unsigned dw,dh;
        if (retro_platform()==FC) {
            unsigned scale=d->var.xres/w;
            if (d->var.yres/h<scale) scale=d->var.yres/h;
            if (!scale) return;
            dw=w*scale; dh=h*scale;
        } else {
            // GBA uses square pixels. TV consoles use a 4:3 display.
            unsigned aw=retro_platform()==GBA?3:4, ah=retro_platform()==GBA?2:3;
            dw=d->var.xres; dh=dw*ah/aw;
            if (dh>d->var.yres) {dh=d->var.yres; dw=dh*aw/ah;}
        }
        unsigned left=d->var.xoffset+(d->var.xres-dw)/2;
        unsigned top=d->var.yoffset+(d->var.yres-dh)/2;
        if ((size_t)(top+dh-1)*d->fix.line_length+(size_t)(left+dw)*d->pixel_bytes>d->fix.smem_len) return;
        bool native=d->pixel_bytes==4 && d->var.red.offset==16 && d->var.green.offset==8 &&
            d->var.blue.offset==0 && d->var.red.length==8 && d->var.green.length==8 && d->var.blue.length==8;
        static unsigned source_x[1024], last_w, last_dw;
        if (dw>sizeof(source_x)/sizeof(source_x[0])) return;
        if (w!=last_w || dw!=last_dw) {
            for (unsigned x=0;x<dw;x++) source_x[x]=x*w/dw;
            last_w=w; last_dw=dw;
        }
        for (unsigned y=0;y<dh;y++) {
            uint8_t *row=d->memory+(top+y)*d->fix.line_length+left*d->pixel_bytes;
            unsigned sy=y*h/dh;
            if (y && sy==(y-1)*h/dh) {memcpy(row,row-d->fix.line_length,dw*d->pixel_bytes); continue;}
            const uint32_t *src=frame+sy*w;
            if (native) {
                uint32_t *out=(uint32_t *)row;
                for (unsigned x=0;x<dw;x++) out[x]=src[source_x[x]]|0xff000000;
            } else {
                for (unsigned x=0;x<dw;x++) {
                    uint32_t rgb=src[source_x[x]];
                    uint32_t c=component((rgb>>16)&255,d->var.red)|component((rgb>>8)&255,d->var.green)|
                        component(rgb&255,d->var.blue)|component(255,d->var.transp);
                    memcpy(row+x*d->pixel_bytes,&c,d->pixel_bytes);
                }
            }
        }
        return;
    }
    if(had_retro){memset(d->memory,0,d->fix.smem_len);had_retro=false;}
    for (int y = 0; y < HEIGHT; y++) {
        uint8_t *row = d->memory + (size_t)(d->top + y*d->scale)*d->fix.line_length +
                       d->left*d->pixel_bytes;
        uint8_t *p = row;
        for (int x = 0; x < WIDTH; x++) {
            uint32_t color = d->palette[screen[y][x]];
            for (int i = 0; i < d->scale; i++) {
                memcpy(p, &color, d->pixel_bytes);
                p += d->pixel_bytes;
            }
        }
        for (int i = 1; i < d->scale; i++) memcpy(row + i*d->fix.line_length, row, p-row);
    }
}

static bool bit(const uint8_t *bits, unsigned code) { return bits[code/8] & (1u << (code%8)); }

static int open_pad(void) {
    glob_t paths = {0};
    int found = -1;
    if (glob("/dev/input/event*", 0, NULL, &paths) == 0) {
        for (size_t i = 0; i < paths.gl_pathc; i++) {
            int fd = open(paths.gl_pathv[i], O_RDONLY | O_CLOEXEC);
            if (fd < 0) continue;
            uint8_t bits[(KEY_MAX + 8)/8] = {0};
            if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) >= 0 &&
                bit(bits, BTN_DPAD_UP) && bit(bits, BTN_EAST)) { found = fd; break; }
            close(fd);
        }
    }
    globfree(&paths);
    return found;
}

static bool poll_pad(int fd, uint16_t *held, bool *home) {
    uint8_t bits[(KEY_MAX + 8)/8] = {0};
    if (ioctl(fd, EVIOCGKEY(sizeof(bits)), bits) < 0) return false;
    static const int codes[] = {BTN_EAST,BTN_SOUTH,BTN_SELECT,BTN_START,
                                BTN_DPAD_RIGHT,BTN_DPAD_LEFT,BTN_DPAD_UP,BTN_DPAD_DOWN,
                                BTN_NORTH,BTN_WEST,BTN_TL,BTN_TR,BTN_TL2,BTN_TR2};
    *held = 0;
    for (unsigned i = 0; i < sizeof(codes)/sizeof(codes[0]); i++) if (bit(bits, codes[i])) *held |= 1 << i;
    *home = bit(bits, BTN_MODE);
    return true;
}

static volatile sig_atomic_t exiting, resumed;
static void resume(int sig){(void)sig;resumed=1;}
static void stop(int sig) { (void)sig; exiting = 1; }

int main(int argc, char **argv) {
    struct display d = {0};
    if (argc != 2 || !open_display(&d) || !library_open(argv[1])) return 1;
    // The panel is shared with fbcon. Keep the kernel log and blinking text cursor
    // off it for the lifetime of the graphical player, including child emulators.
    int tty=open("/dev/tty0",O_RDWR|O_CLOEXEC);
    int old_mode=KD_TEXT;
    bool graphics=tty>=0 && ioctl(tty,KDGETMODE,&old_mode)==0 && ioctl(tty,KDSETMODE,KD_GRAPHICS)==0;
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCONT, resume);
    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    FILE *audio = popen("exec /usr/bin/aplay -q -t raw -f S16_LE -c 2 -r 32768", "w");
    int pcm_fd = audio ? fileno(audio) : -1;
    if (pcm_fd >= 0 && fcntl(pcm_fd, F_SETFL, O_NONBLOCK) < 0) pcm_fd = -1;

    int fd = -1, recheck = 0;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    bool menu_visible=false;
    unsigned drawn=0, menu_age=0;
    while (!exiting) {
        if (fd < 0 && recheck-- <= 0) { fd = open_pad(); recheck = 60; }
        uint16_t held = 0;
        bool home = false;
        if (fd >= 0 && !poll_pad(fd, &held, &home)) { close(fd); fd = -1; }
        if(library_tick(held,home,pcm_fd)){
            if(menu_visible)memset(d.memory,0,d.fix.smem_len);
            menu_visible=false;paint(&d);
        }else{
            if(resumed || !menu_visible || drawn!=gallery_revision || (!graphics && ++menu_age>=60)){
                resumed=0;menu_age=0;paint_menu(&d);
            }
            drawn=gallery_revision;menu_visible=true;
        }
        next.tv_nsec += 16742706L;
        if (next.tv_nsec >= 1000000000L) { next.tv_sec++; next.tv_nsec -= 1000000000L; }
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec > next.tv_sec || (now.tv_sec == next.tv_sec && now.tv_nsec > next.tv_nsec)) next = now;
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    library_close();
    if (fd >= 0) close(fd);
    if (audio) pclose(audio);
    munmap(d.memory, d.fix.smem_len);
    if(graphics)ioctl(tty,KDSETMODE,old_mode);
    if(tty>=0)close(tty);
    return 0;
}
