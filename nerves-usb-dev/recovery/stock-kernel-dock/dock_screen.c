// A one-game hardware acceptance run using Pocket Arcade's original renderer,
// input mapping and GB engine. The regular gallery executable stays untouched.
#define main pocket_gallery_main
#include "linux.c"
#undef main
#include <errno.h>
struct region { unsigned x,y,w,h; const unsigned char *bits; };
#include "expect.h"

static bool text_matches(const struct region *s) {
    for (unsigned i=0; i<s->w*s->h; ++i) {
        unsigned shade = screen[s->y+i/s->w][s->x+i%s->w];
        if ((shade>=2) != ((s->bits[i/8] >> (i%8)) & 1)) return false;
    }
    return true;
}

static bool step_frames(struct display *d, uint16_t keys, unsigned count) {
    for (unsigned i=0; i<count; ++i) {
        if (!game_frame(keys,-1)) return false;
        if (d) { paint(d); usleep(16667); }
    }
    return true;
}

static bool wait_screen(struct display *d,const struct region *goal) {
    for (unsigned i=0; i<450; ++i) {
        if (!step_frames(d,0,1)) return false;
        if (text_matches(goal)) return true;
    }
    return false;
}

static bool tap_button(struct display *d, uint16_t key) {
    return step_frames(d,key,4) && step_frames(d,0,8);
}

static bool snapshot(const char *file,const struct display *d) {
    FILE *p=fopen(file,"wb");
    if (!p) return false;
    fprintf(p,"P5\n160 144\n255\n");
    bool matches=true;
    for (unsigned y=0; y<HEIGHT; ++y) for (unsigned x=0; x<WIDTH; ++x) {
        unsigned value=screen[y][x];
        fputc(255-85*value,p);
        if (d) {
            size_t pos=(size_t)(d->top+y*d->scale)*d->fix.line_length+(size_t)(d->left+x*d->scale)*d->pixel_bytes;
            uint32_t pixel=0;
            memcpy(&pixel,d->memory+pos,d->pixel_bytes);
            if (pixel != d->palette[value]) matches=false;
        }
    }
    if (ferror(p)) matches=false;
    return fclose(p)==0 && matches;
}

int main(int argc,char **argv) {
    bool offline=argc==4 && strcmp(argv[3],"--headless")==0;
    if ((argc!=3 && !offline) || chdir(argv[2])) return 2;
    struct display fb={0}, *d=offline?NULL:&fb;
    if (d && !open_display(d)) { perror("opening the panel framebuffer"); return 3; }
    if (!game_open(argv[1])) { fprintf(stderr,"cannot open DockShift\n"); return 4; }
    bool passed=wait_screen(d,&title) && snapshot("title.pgm",d) &&
        tap_button(d,START) && wait_screen(d,&level) && snapshot("first-level.pgm",d) &&
        tap_button(d,RIGHT) && tap_button(d,RIGHT) && wait_screen(d,&clear) &&
        text_matches(&moves) && snapshot("first-clear.pgm",d);
    if (!passed) {
        snapshot("unexpected.pgm",d);
        fprintf(stderr,"DockShift first level validation failed\n");return 5;
    }
    FILE *out=fopen("result.tmp","w");
    if (!out) return 6;
    fprintf(out,"{\"level\":1,\"moves\":2,\"screen\":\"DOCK CLEARED\",\"panel_memory_verified\":%s}\n",
            offline?"false":"true");
    if (fflush(out) || fsync(fileno(out)) || fclose(out) || rename("result.tmp","result.json")) return 6;
    puts("DockShift first level cleared in two moves.");fflush(stdout);
    if (!offline) {
        // The first clear stays on the panel. Menu returns to the Pocket Arcade gallery.
        int fd=-1;unsigned retry=0;
        while (true) {
            uint16_t held=0;bool menu=false;
            if (fd<0 && retry++%60==0) fd=open_pad();
            if (fd>=0 && !poll_pad(fd,&held,&menu)) {close(fd);fd=-1;}
            if (menu || !step_frames(d,held,1)) break;
        }
        if (fd>=0) close(fd);
    }
    game_close();return 0;
}
