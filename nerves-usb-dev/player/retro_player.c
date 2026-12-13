#include "retro_player.h"
#include "scores.h"
#include "emulator.h"
#include "vendor/fceumm/libretro.h"
#include <dlfcn.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FUNCTIONS(X) X(set_environment) X(set_video_refresh) X(set_audio_sample) X(set_audio_sample_batch) \
    X(get_system_info) X(set_input_poll) X(set_input_state) X(init) X(deinit) X(load_game) X(unload_game) \
    X(run) X(get_system_av_info) X(get_memory_data) X(get_memory_size) X(set_controller_port_device)
#define DECLARE(f) static __typeof__(&retro_##f) core_##f;
FUNCTIONS(DECLARE)
static void *core;
static bool loaded;
static unsigned width,height,rate,phase;
static uint16_t buttons;
static enum platform_id active;
static enum retro_pixel_format pixels;
static uint8_t *content;
static const uint8_t *gba_ewram;
static size_t gba_ewram_size;
static const char *system_directory;
static char save_directory[PATH_MAX];
static bool card_mode, write_saves, requested_exit;
static struct retro_frame_time_callback frame_clock;
static unsigned video_count, rotation;
static bool panel_output, frame_on_panel, virtua_tennis, discard_video;
static int16_t stick_x, stick_y;
static double frame_rate;
static float aspect;
static struct { char *key, *value; } *options;
static size_t option_count;
static int audio;
static uint32_t rgb[1024*576];
static char save_path[PATH_MAX];

#ifdef __aarch64__
#define CARD_GL_PATH "/data/pocket-arcade/stock/card-gl.so"
static struct {
    void *module;
    bool requested, ready;
    bool (*setup)(struct retro_hw_render_callback *);
    bool (*create)(unsigned, unsigned);
    bool (*read)(unsigned, unsigned, uint32_t *, size_t);
    bool (*present)(unsigned,unsigned);
    void (*release)(void);
} gl;
static bool request_card_gl(struct retro_hw_render_callback *callback) {
    if (!callback || gl.ready) return false;
    if (!gl.module) {
        gl.module=dlopen(CARD_GL_PATH,RTLD_NOW|RTLD_LOCAL);
        if (!gl.module) {fprintf(stderr,"%s: %s\n",CARD_GL_PATH,dlerror());return false;}
        gl.setup=dlsym(gl.module,"card_gl_setup");
        gl.create=dlsym(gl.module,"card_gl_create");
        gl.read=dlsym(gl.module,"card_gl_read");
        gl.present=dlsym(gl.module,"card_gl_present");
        gl.release=dlsym(gl.module,"card_gl_release");
        if (!gl.setup || !gl.create || !gl.read || !gl.release) {
            fprintf(stderr,"Incomplete card EGL module\n");
            dlclose(gl.module);memset(&gl,0,sizeof(gl));return false;
        }
    }
    if (gl.setup(callback)) {gl.requested=true;return true;}
    return false;
}
#endif
static void release_card_gl(void) {
#ifdef __aarch64__
    if (gl.module) {gl.release();dlclose(gl.module);memset(&gl,0,sizeof(gl));}
#endif
}
static void clear_options(void) {
    for (size_t i=0; i<option_count; i++) { free(options[i].key); free(options[i].value); }
    free(options); options=NULL; option_count=0;
}
static bool set_options(const struct retro_variable *vars) {
    clear_options();
    if (!vars) return false;
    size_t count=0;
    while (vars[count].key) count++;
    options=calloc(count,sizeof(*options));
    if (count && !options) return false;
    for (size_t i=0; i<count; i++) {
        const char *start=vars[i].value ? strchr(vars[i].value,';') : NULL;
        if (!start) continue;
        do { start++; } while (*start==' ');
        options[option_count].key=strdup(vars[i].key);
        options[option_count].value=strndup(start,strcspn(start,"|"));
        option_count++;
        if (!options[option_count-1].key || !options[option_count-1].value) {
            clear_options(); return false;
        }
    }
    return true;
}
static void log_core(enum retro_log_level level,const char *fmt,...) {
    if(level<RETRO_LOG_WARN) return;
    va_list ap; va_start(ap,fmt); vfprintf(stderr,fmt,ap); va_end(ap);
}
static bool environment(unsigned cmd,void *data) {
    if (card_mode) {
        switch(cmd) {
#ifdef __aarch64__
        case RETRO_ENVIRONMENT_SET_HW_RENDER: return request_card_gl(data);
        case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
            if (!data || access(CARD_GL_PATH,R_OK)) return false;
            *(enum retro_hw_context_type *)data=RETRO_HW_CONTEXT_OPENGLES2;return true;
#endif
        case RETRO_ENVIRONMENT_SHUTDOWN: requested_exit=true; return true;
        case RETRO_ENVIRONMENT_SET_VARIABLES: return set_options(data);
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            struct retro_variable *v=data;
            if (!v || !v->key) return false;
            if (virtua_tennis && !strcmp(v->key,"reicast_internal_resolution")) {
                v->value="320x240"; return true;
            }
            if (virtua_tennis && !strcmp(v->key,"reicast_alpha_sorting")) {
                v->value="per-strip (fast, least accurate)"; return true;
            }
            if (!strcmp(v->key,"ppsspp_backend")) { v->value="none"; return true; }
            if (!strcmp(v->key,"ppsspp_software_rendering")) { v->value="enabled"; return true; }
            if (!strcmp(v->key,"parallel-n64-gfxplugin")) { v->value="angrylion"; return true; }
            if (!strcmp(v->key,"parallel-n64-rspplugin")) { v->value="parallel"; return true; }
            v->value=NULL;
            for (size_t i=0;i<option_count;i++) {
                if (!strcmp(v->key,options[i].key)) { v->value=options[i].value; break; }
            }
            return v->value!=NULL;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            ((struct retro_log_callback *)data)->log=log_core; return true;
        case RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK:
            if (!data) return false;
            frame_clock=*(const struct retro_frame_time_callback *)data;
            return true;
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
            aspect=((const struct retro_game_geometry *)data)->aspect_ratio; return true;
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            const struct retro_system_av_info *av=data;
            aspect=av->geometry.aspect_ratio; frame_rate=av->timing.fps;
            rate=(unsigned)(av->timing.sample_rate+0.5); return true;
        }
        case RETRO_ENVIRONMENT_SET_ROTATION: rotation=*(unsigned *)data%4; return true;
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
        case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES:
            *(uint64_t *)data=(1u<<RETRO_DEVICE_JOYPAD)|(1u<<RETRO_DEVICE_ANALOG); return true;
        }
    }
    switch(cmd){
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: {
        if (active!=GBA || !data) return false;
        const struct retro_memory_map *map=data;
        gba_ewram=NULL;
        gba_ewram_size=0;
        for (unsigned i=0;i<map->num_descriptors;i++) {
            const struct retro_memory_descriptor *region=&map->descriptors[i];
            if (region->start==0x02000000 && region->ptr && region->len>=0x708) {
                gba_ewram=(const uint8_t *)region->ptr+region->offset;
                gba_ewram_size=region->len;
                break;
            }
        }
        return true;
    }
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        enum retro_pixel_format requested = *(enum retro_pixel_format *)data;
        if (requested != RETRO_PIXEL_FORMAT_XRGB8888 && requested != RETRO_PIXEL_FORMAT_RGB565 &&
            requested != RETRO_PIXEL_FORMAT_0RGB1555) return false;
        pixels = requested;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data=system_directory; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data=save_directory; return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool *)data=true;return true;
    case RETRO_ENVIRONMENT_GET_OVERSCAN:case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool *)data=false;return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned *)data=0;return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:*(int *)data=3;return true;
    default:return false;
    }
}
static void video(const void *frame,unsigned w,unsigned h,size_t pitch) {
    unsigned bytes = pixels == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2;
    if (discard_video || !frame || !w || !h || (size_t)w>sizeof(rgb)/sizeof(*rgb)/h || w>4096 || h>4096) return;
    frame_on_panel=false;
    if (frame==RETRO_HW_FRAME_BUFFER_VALID) {
#ifdef __aarch64__
        if (panel_output && gl.ready && gl.present && !rotation &&
            aspect>1.32f && aspect<1.34f && gl.present(w,h)) {
            frame_on_panel=true; width=w; height=h; video_count++; return;
        }
        if (card_mode && gl.ready && gl.read(w,h,rgb,sizeof(rgb)/sizeof(*rgb))) {
            width=w;height=h;video_count++;
        }
#endif
        return;
    }
    if (pitch<(size_t)w*bytes) return;
    video_count++;
    width=w;
    height=h;
    for (unsigned y=0; y<h; y++) {
        const uint8_t *row=(const uint8_t *)frame+y*pitch;
        uint32_t *out=rgb+y*w;
        if (bytes==4) {
            memcpy(out,row,w*4);
        } else {
            const uint16_t *in=(const uint16_t *)row;
            unsigned green_bits=pixels==RETRO_PIXEL_FORMAT_RGB565?6:5;
            for (unsigned x=0; x<w; x++) {
                unsigned r=(in[x]>>(5+green_bits))&31, g=(in[x]>>5)&((1u<<green_bits)-1), b=in[x]&31;
                r=(r<<3)|(r>>2); b=(b<<3)|(b>>2);
                g=green_bits==6?(g<<2)|(g>>4):(g<<3)|(g>>2);
                out[x]=(r<<16)|(g<<8)|b;
            }
        }
    }
}
enum platform_id retro_platform(void) { return loaded ? active : PLATFORM_COUNT; }
void retro_discard_video(bool discard) { discard_video=discard; }
void retro_use_panel(bool enabled) { panel_output=enabled; }
bool retro_frame_on_panel(void) { return frame_on_panel; }
unsigned retro_video_count(void) { return video_count; }
double retro_fps(void) { return frame_rate; }
float retro_aspect(void) { return aspect; }
unsigned retro_rotation(void) { return rotation; }
bool retro_requested_exit(void) { return requested_exit; }
void retro_card_stick(int16_t x,int16_t y) { stick_x=x; stick_y=y; }
const uint32_t *retro_picture(unsigned *w,unsigned *h) {
    *w=width;*h=height;
    return loaded && width && height?rgb:NULL;
}
static size_t samples(const int16_t *in,size_t frames) {
    if(audio<0 || !rate)return frames;
    int16_t buf[2048];
    size_t used=0;
    for(size_t i=0;i<frames;i++){
        phase+=32768;
        while(phase>=rate){
            phase-=rate;
            buf[used++]=in[i*2];buf[used++]=in[i*2+1];
            if(used==2048){(void)write(audio,buf,sizeof(buf));used=0;}
        }
    }
    if(used)(void)write(audio,buf,used*sizeof(*buf));
    return frames;
}
static void sample(int16_t l,int16_t r){int16_t pair[]={l,r};samples(pair,1);}
static void poll(void){}
static int16_t input(unsigned port,unsigned dev,unsigned index,unsigned id) {
    static const uint16_t keys[]={B,Y,SELECT,START,UP,DOWN,LEFT,RIGHT,A,X,L,R,L2,R2};
    if (card_mode && !port && dev==RETRO_DEVICE_ANALOG && index==RETRO_DEVICE_INDEX_ANALOG_LEFT) {
        if (id==RETRO_DEVICE_ID_ANALOG_X) return stick_x;
        if (id==RETRO_DEVICE_ID_ANALOG_Y) return stick_y;
    }
    if (port || dev!=RETRO_DEVICE_JOYPAD || index) return 0;
    if (card_mode && id==RETRO_DEVICE_ID_JOYPAD_MASK) {
        unsigned mask=0;
        for (unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++) if (buttons&keys[i]) mask|=1u<<i;
        return (int16_t)mask;
    }
    return id<sizeof(keys)/sizeof(keys[0]) && (buttons&keys[id])?1:0;
}

static bool open_with(enum platform_id id,const char *path,const char *lib) {
    active=id;
    panel_output=frame_on_panel=discard_video=false;
    frame_clock=(struct retro_frame_time_callback){0};
    gba_ewram=NULL;
    gba_ewram_size=0;
    pixels=RETRO_PIXEL_FORMAT_0RGB1555;
    requested_exit=false; video_count=rotation=0; stick_x=stick_y=0; aspect=0; frame_rate=60;
    core=dlopen(lib,RTLD_NOW|RTLD_LOCAL);
    if(!core){fprintf(stderr,"%s: %s\n",lib,dlerror());return false;}
#define FIND(f) if(!(core_##f=dlsym(core,"retro_" #f)))goto fail;
    FUNCTIONS(FIND)
#undef FIND
    core_set_environment(environment);core_set_video_refresh(video);
    core_set_input_poll(poll);core_set_input_state(input);
    core_set_audio_sample(sample);core_set_audio_sample_batch(samples);
    audio=-1;width=height=phase=0;
    core_init();
    struct retro_game_info game={.path=path};
    struct retro_system_info info={0};
    core_get_system_info(&info);
    if (!info.need_fullpath) {
        FILE *rom=fopen(path,"rb");
        if (!rom) goto initialized_fail;
        long size=-1;
        if (!fseek(rom,0,SEEK_END)) size=ftell(rom);
        if (size>0 && size<=(card_mode?256:id==GBA?32:8)*1024*1024 && !fseek(rom,0,SEEK_SET)) {
            content=malloc((size_t)size);
            if (content && fread(content,1,(size_t)size,rom)==(size_t)size) {
                game.data=content; game.size=(size_t)size;
            }
        }
        fclose(rom);
        if (!game.data) goto initialized_fail;
    }
    if (!core_load_game(&game)) goto initialized_fail;
    loaded=true;
    core_set_controller_port_device(0,RETRO_DEVICE_JOYPAD);
    // Flycast attaches the controller's VMU after all four ports are configured.
    if (card_mode && info.library_name && !strcmp(info.library_name,"Flycast")) {
        for (unsigned port=1;port<4;port++)
            core_set_controller_port_device(port,RETRO_DEVICE_NONE);
    }
    struct retro_system_av_info av={0};
    core_get_system_av_info(&av);rate=(unsigned)(av.timing.sample_rate+0.5);
    frame_rate=av.timing.fps; aspect=av.geometry.aspect_ratio;
#ifdef __aarch64__
    if (card_mode && gl.requested) {
        if (!gl.create(av.geometry.max_width,av.geometry.max_height)) {
            fprintf(stderr,"Could not initialize requested hardware renderer\n");
            release_card_gl();core_unload_game();loaded=false;goto initialized_fail;
        }
        gl.ready=true;
    }
#endif
    size_t size=core_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    void *ram=core_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if(size && ram){
        FILE *f=fopen(save_path,"rb");
        if(f){(void)fread(ram,1,size,f);fclose(f);}
    }
    return true;
initialized_fail:
    release_card_gl();
    core_deinit(); free(content); content=NULL;
fail:
    clear_options(); dlclose(core);core=NULL;return false;
}
bool retro_open(enum platform_id id,const char *path) {
    if (id<=GB || id>=PLATFORM_COUNT) return false;
    if(snprintf(save_path,sizeof(save_path),"%s.sav",path)>=(int)sizeof(save_path))return false;
    snprintf(save_directory,sizeof(save_directory),"%s",path);
    char *slash=strrchr(save_directory,'/');
    if (slash) *slash=0; else strcpy(save_directory,".");
    system_directory="/usr/local/share/pocket-games"; card_mode=false; write_saves=true;
    const char *lib=getenv(platforms[id].core_override);
    return open_with(id,path,lib?lib:platforms[id].core_file);
}
bool retro_open_card(const char *library,const char *path,const char *bios_directory,
                     const char *saves,const char *save_id,bool write_sram) {
    if (!save_id[0] || strchr(save_id,'/') || !strcmp(save_id,".") || !strcmp(save_id,"..") ||
        snprintf(save_path,sizeof(save_path),"%s/%s.sav",saves,save_id)>=(int)sizeof(save_path) ||
        snprintf(save_directory,sizeof(save_directory),"%s",saves)>=(int)sizeof(save_directory)) return false;
    // Catalogue ID of the tested Dreamcast CHD. Other Flycast titles retain
    // their own resolution and transparency defaults.
    virtua_tennis=!strcmp(save_id,"ac173425ea0e5935");
    system_directory=bios_directory; card_mode=true; write_saves=write_sram;
    return open_with(PLATFORM_COUNT,path,library);
}
void retro_frame(uint16_t held,int fd) {
    buttons=held;audio=fd;
    if (card_mode && frame_clock.callback)
        frame_clock.callback(frame_rate>0 ? (retro_usec_t)(1000000.0/frame_rate+0.5) : frame_clock.reference);
    core_run();
    if (card_mode) return;
    if (active==GBA && gba_ewram)
        scores_retro(gba_ewram,gba_ewram_size);
    else
        scores_retro(core_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),core_get_memory_size(RETRO_MEMORY_SYSTEM_RAM));
}
void retro_close(void) {
    if(!loaded)return;
    size_t size=core_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    void *ram=core_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if(write_saves && (!card_mode || video_count) && size && ram){
        char tmp[PATH_MAX+8];
        snprintf(tmp,sizeof(tmp),"%s.XXXXXX",save_path);
        int fd=mkstemp(tmp);
        if(fd>=0){
            bool ok=write(fd,ram,size)==(ssize_t)size && fsync(fd)==0;
            if(close(fd)<0 || !ok || rename(tmp,save_path)<0)unlink(tmp);
        }
    }
    release_card_gl();core_unload_game();core_deinit();clear_options();free(content);content=NULL;dlclose(core);core=NULL;loaded=false;width=height=0;
}
