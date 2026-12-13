#define _GNU_SOURCE
#include "card-gl.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <GLES2/gl2ext.h>
#include <gbm.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct renderer {
    EGLDisplay display;
    EGLContext context;
    EGLSurface surface;
    struct gbm_device *gbm;
    int fd;
    void *gles;
    PFNGLREADBUFFERPROC read_buffer;
    unsigned es_version, width, height;
    bool reset;
    struct retro_hw_render_callback cb;
    GLuint fbo, texture, depth;
    uint8_t *rgba;
    size_t capacity;
};
static struct renderer gl={.fd=-1};

static uintptr_t current_fbo(void) { return gl.fbo; }
static retro_proc_address_t get_proc(const char *name) {
    if (!name || !gl.context) return NULL;
    retro_proc_address_t proc=(retro_proc_address_t)eglGetProcAddress(name);
    return proc ? proc : (gl.gles ? (retro_proc_address_t)dlsym(gl.gles,name) : NULL);
}

static bool extension(const char *list,const char *name) {
    size_t n=strlen(name);
    const char *p=list;
    while (p && (p=strstr(p,name))) {
        if ((p==list || p[-1]==' ') && (!p[n] || p[n]==' ')) return true;
        p+=n;
    }
    return false;
}

/* Import the active RG40XXV panel buffer into GLES without changing KMS modes.
 * The existing framebuffer readback path remains available on other layouts. */


static struct { bool attempted; GLuint fbo, color; GLsync pending; } panel;

static void release_panel(void) {
    if (panel.pending) glDeleteSync(panel.pending);
    if (panel.fbo) glDeleteFramebuffers(1,&panel.fbo);
    if (panel.color) glDeleteRenderbuffers(1,&panel.color);
    memset(&panel,0,sizeof(panel));
}

static int panel_buffer(int *stride) {
    int fd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC), dma=-1;
    if (fd<0) return -1;
    drmModeRes *res=drmModeGetResources(fd);
    for (int i=0;res && i<res->count_connectors && dma<0;i++) {
        drmModeConnector *conn=drmModeGetConnectorCurrent(fd,res->connectors[i]);
        drmModeEncoder *enc=NULL;
        if (conn && conn->connector_type==DRM_MODE_CONNECTOR_DSI && conn->connection==DRM_MODE_CONNECTED && conn->encoder_id)
            enc=drmModeGetEncoder(fd,conn->encoder_id);
        if (conn) drmModeFreeConnector(conn);
        drmModeCrtc *crtc=enc && enc->crtc_id ? drmModeGetCrtc(fd,enc->crtc_id) : NULL;
        if (enc) drmModeFreeEncoder(enc);
        if (crtc && crtc->mode_valid && crtc->width==640 && crtc->height==480) {
            drmModeFB2 *fb=drmModeGetFB2(fd,crtc->buffer_id);
            if (fb && fb->width==640 && fb->height==480 && fb->pixel_format==DRM_FORMAT_XRGB8888 &&
                fb->handles[0] && !fb->offsets[0] && (!fb->modifier || fb->modifier==DRM_FORMAT_MOD_INVALID)) {
                if (drmPrimeHandleToFD(fd,fb->handles[0],DRM_CLOEXEC|DRM_RDWR,&dma)==0)
                    *stride=(int)fb->pitches[0];
            }
            if (fb) drmModeFreeFB2(fb);
        }
        if (crtc) drmModeFreeCrtc(crtc);
    }
    if (res) drmModeFreeResources(res);
    close(fd);
    return dma;
}

static bool open_panel(void) {
    if (panel.attempted) return panel.fbo!=0;
    panel.attempted=true;
    if (gl.es_version<3 || !extension(eglQueryString(gl.display,EGL_EXTENSIONS),"EGL_EXT_image_dma_buf_import"))
        return false;
    PFNEGLCREATEIMAGEKHRPROC create=(PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroy=(PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
    PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC bind_image=
        (PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC)eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES");
    if (!create || !destroy || !bind_image) return false;
    int stride=0, dma=panel_buffer(&stride);
    if (dma<0) return false;
    EGLint attrs[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_LINUX_DRM_FOURCC_EXT,DRM_FORMAT_XRGB8888,
        EGL_DMA_BUF_PLANE0_FD_EXT,dma,EGL_DMA_BUF_PLANE0_OFFSET_EXT,0,EGL_DMA_BUF_PLANE0_PITCH_EXT,stride,EGL_NONE};
    EGLImageKHR img=create(gl.display,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,NULL,attrs);
    close(dma);
    if (img==EGL_NO_IMAGE_KHR) return false;
    GLint rbo,previous;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&rbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&previous);
    glGenRenderbuffers(1,&panel.color); glBindRenderbuffer(GL_RENDERBUFFER,panel.color);
    bind_image(GL_RENDERBUFFER,img);
    glGenFramebuffers(1,&panel.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER,panel.fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,panel.color);
    bool ok=glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)previous);
    glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)rbo); destroy(gl.display,img);
    if (!ok) {release_panel();panel.attempted=true;}
    if (ok) fprintf(stderr,"card-gl: panel DMA-BUF 640x480\n");
    return ok;
}

bool card_gl_present(unsigned w,unsigned h) {
    if (!gl.reset || !w || !h || w>gl.width || h>gl.height || !open_panel()) return false;
    // Limit the render queue to one blit. A video callback then tracks a
    // completed panel update with at most a single outstanding frame.
    if (panel.pending) {
        GLenum done=glClientWaitSync(panel.pending,GL_SYNC_FLUSH_COMMANDS_BIT,GL_TIMEOUT_IGNORED);
        glDeleteSync(panel.pending); panel.pending=NULL;
        if (done==GL_WAIT_FAILED) { release_panel(); panel.attempted=true; return false; }
    }
    GLint read,draw,buf;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,gl.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,panel.fbo);
    glGetIntegerv(GL_READ_BUFFER,&buf); glReadBuffer(GL_COLOR_ATTACHMENT0);
    GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    for (int i=0;i<8 && glGetError()!=GL_NO_ERROR;i++) {}
    glBlitFramebuffer(0,gl.cb.bottom_left_origin?(int)h:0,(int)w,gl.cb.bottom_left_origin?0:(int)h,
                      0,0,640,480,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    bool ok=glGetError()==GL_NO_ERROR;
    if (ok) {
        panel.pending=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        if (panel.pending) glFlush(); else glFinish();
    }
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glReadBuffer((GLenum)buf);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)draw);
    if (!ok) {release_panel();panel.attempted=true;}
    return ok;
}

static void close_display(void) {
    if (gl.display!=EGL_NO_DISPLAY) {
        if (gl.context!=EGL_NO_CONTEXT) {
            eglMakeCurrent(gl.display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            eglDestroyContext(gl.display,gl.context);
        }
        if (gl.surface!=EGL_NO_SURFACE) eglDestroySurface(gl.display,gl.surface);
        eglTerminate(gl.display);
    }
    if (gl.gbm) gbm_device_destroy(gl.gbm);
    if (gl.fd>=0) close(gl.fd);
    gl.display=EGL_NO_DISPLAY; gl.surface=EGL_NO_SURFACE; gl.context=EGL_NO_CONTEXT;
    gl.gbm=NULL; gl.fd=-1;
}

void card_gl_release(void) {
    if (gl.context!=EGL_NO_CONTEXT && eglMakeCurrent(gl.display,gl.surface,gl.surface,gl.context)) {
        if (gl.reset && gl.cb.context_destroy) {
            gl.reset=false;
            gl.cb.context_destroy();
        }
        release_panel();
        if (gl.fbo) glDeleteFramebuffers(1,&gl.fbo);
        if (gl.texture) glDeleteTextures(1,&gl.texture);
        if (gl.depth) glDeleteRenderbuffers(1,&gl.depth);
    }
    close_display();
    if (gl.gles) dlclose(gl.gles);
    free(gl.rgba);
    gl=(struct renderer){.fd=-1};
}

static bool open_display(EGLenum platform,unsigned major,unsigned minor,bool debug) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform=(PFNEGLGETPLATFORMDISPLAYEXTPROC)
        eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (!get_platform) return false;
    if (platform==EGL_PLATFORM_GBM_KHR) {
        gl.fd=open("/dev/dri/renderD128",O_RDWR|O_CLOEXEC);
        if (gl.fd<0 || !(gl.gbm=gbm_create_device(gl.fd))) return false;
    }
    gl.display=get_platform(platform,gl.gbm,NULL);
    EGLint egl_major=0,egl_minor=0;
    if (gl.display==EGL_NO_DISPLAY || !eglInitialize(gl.display,&egl_major,&egl_minor) ||
        !eglBindAPI(EGL_OPENGL_ES_API)) return false;
    const char *ext=eglQueryString(gl.display,EGL_EXTENSIONS);
    bool egl15=egl_major>1 || (egl_major==1 && egl_minor>=5);
    bool without_surface=egl15 || extension(ext,"EGL_KHR_surfaceless_context");
    EGLint config_attrs[]={
        EGL_RENDERABLE_TYPE,major>=3?EGL_OPENGL_ES3_BIT_KHR:EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE,without_surface?0:EGL_PBUFFER_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE
    };
    EGLConfig config;
    EGLint count;
    if (!eglChooseConfig(gl.display,config_attrs,&config,1,&count) || !count) return false;
    bool create_attrs=egl15 || extension(ext,"EGL_KHR_create_context");
    if (!create_attrs && minor!=0) return false;
    EGLint attrs[9]={EGL_CONTEXT_CLIENT_VERSION,(EGLint)major};
    unsigned i=2;
    if (minor) { attrs[i++]=EGL_CONTEXT_MINOR_VERSION_KHR; attrs[i++]=(EGLint)minor; }
    if (debug && create_attrs) { attrs[i++]=EGL_CONTEXT_FLAGS_KHR; attrs[i++]=EGL_CONTEXT_OPENGL_DEBUG_BIT_KHR; }
    attrs[i]=EGL_NONE;
    gl.context=eglCreateContext(gl.display,config,EGL_NO_CONTEXT,attrs);
    if (gl.context==EGL_NO_CONTEXT) return false;
    if (!without_surface) {
        const EGLint size[]={EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};
        gl.surface=eglCreatePbufferSurface(gl.display,config,size);
        if (gl.surface==EGL_NO_SURFACE) return false;
    }
    if (!eglMakeCurrent(gl.display,gl.surface,gl.surface,gl.context)) return false;
    const char *version=(const char *)glGetString(GL_VERSION);
    unsigned actual_major=0,actual_minor=0;
    if (!version || sscanf(version,"OpenGL ES %u.%u",&actual_major,&actual_minor)!=2 ||
        actual_major<major || (actual_major==major && actual_minor<minor)) return false;
    gl.es_version=actual_major;
    if (actual_major>=3) {
        gl.read_buffer=(PFNGLREADBUFFERPROC)get_proc("glReadBuffer");
        if (!gl.read_buffer) return false;
    }
    fprintf(stderr,"card-gl: %s, %s, %s\n",platform==EGL_PLATFORM_GBM_KHR?"GBM":"surfaceless",
            glGetString(GL_RENDERER),version);
    return true;
}

bool card_gl_setup(struct retro_hw_render_callback *request) {
    if (!request || !request->context_reset || gl.reset) return false;
    unsigned major=0, minor=0;
    switch (request->context_type) {
    case RETRO_HW_CONTEXT_OPENGLES2: major=2; break;
    case RETRO_HW_CONTEXT_OPENGLES3: major=3; break;
    case RETRO_HW_CONTEXT_OPENGLES_VERSION: major=request->version_major; minor=request->version_minor; break;
    default: return false;
    }
    if ((major!=2 && major!=3) || minor>9) return false;
    card_gl_release();
    if (!open_display(EGL_PLATFORM_SURFACELESS_MESA,major,minor,request->debug_context)) {
        close_display();
        if (!open_display(EGL_PLATFORM_GBM_KHR,major,minor,request->debug_context)) {
            close_display(); return false;
        }
    }
    gl.gles=dlopen("libGLESv2.so.2",RTLD_LOCAL|RTLD_LAZY);
    request->get_proc_address=get_proc;
    request->get_current_framebuffer=current_fbo;
    gl.cb=*request;
    return true;
}

bool card_gl_create(unsigned width,unsigned height) {
    if (gl.context==EGL_NO_CONTEXT || gl.reset) return false;
    GLint max_texture=0,max_rbo=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&max_texture); glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&max_rbo);
    if (!width || !height || width>4096 || height>4096 ||
        width>(unsigned)max_texture || height>(unsigned)max_texture ||
        (gl.cb.depth && (width>(unsigned)max_rbo || height>(unsigned)max_rbo))) goto fail;
    glGenTextures(1,&gl.texture); glBindTexture(GL_TEXTURE_2D,gl.texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,(GLsizei)width,(GLsizei)height,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glGenFramebuffers(1,&gl.fbo); glBindFramebuffer(GL_FRAMEBUFFER,gl.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gl.texture,0);
    if (gl.cb.depth) {
        if (gl.cb.stencil && gl.es_version<3 && !extension((const char *)glGetString(GL_EXTENSIONS),
                                                          "GL_OES_packed_depth_stencil")) goto fail;
        glGenRenderbuffers(1,&gl.depth); glBindRenderbuffer(GL_RENDERBUFFER,gl.depth);
        glRenderbufferStorage(GL_RENDERBUFFER,gl.cb.stencil?GL_DEPTH24_STENCIL8:GL_DEPTH_COMPONENT16,
                              (GLsizei)width,(GLsizei)height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,gl.depth);
        if (gl.cb.stencil)
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,gl.depth);
        glBindRenderbuffer(GL_RENDERBUFFER,0);
    }
    glBindTexture(GL_TEXTURE_2D,0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE || glGetError()!=GL_NO_ERROR) goto fail;
    glViewport(0,0,(GLsizei)width,(GLsizei)height);
    gl.width=width; gl.height=height; gl.reset=true;
    gl.cb.context_reset();
    return true;
fail:
    card_gl_release(); return false;
}

bool card_gl_read(unsigned width,unsigned height,uint32_t *xrgb,size_t capacity_pixels) {
    if (!gl.reset || !xrgb || !width || !height || width>gl.width || height>gl.height) return false;
    size_t count=(size_t)width*height;
    if (count>capacity_pixels) return false;
    if (count>gl.capacity) {
        uint8_t *pixels=realloc(gl.rgba,count*4);
        if (!pixels) return false;
        gl.rgba=pixels; gl.capacity=count;
    }
    // glReadPixels ignores viewport, but is affected by a core's FBO, PBO and pack state.
    bool es3=gl.es_version>=3;
    GLenum target=es3?GL_READ_FRAMEBUFFER:GL_FRAMEBUFFER;
    GLint previous_fbo,align,pack=0,row=0,skip_pixels=0,skip_rows=0,read_buffer=GL_COLOR_ATTACHMENT0;
    glGetIntegerv(es3?GL_READ_FRAMEBUFFER_BINDING:GL_FRAMEBUFFER_BINDING,&previous_fbo);
    glBindFramebuffer(target,gl.fbo);
    glGetIntegerv(GL_PACK_ALIGNMENT,&align); glPixelStorei(GL_PACK_ALIGNMENT,1);
    if (es3) {
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack); glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&row); glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip_pixels); glPixelStorei(GL_PACK_SKIP_PIXELS,0);
        glGetIntegerv(GL_PACK_SKIP_ROWS,&skip_rows); glPixelStorei(GL_PACK_SKIP_ROWS,0);
        glGetIntegerv(GL_READ_BUFFER,&read_buffer); gl.read_buffer(GL_COLOR_ATTACHMENT0);
    }
    // Discard pre-existing core errors without letting a lost context loop indefinitely.
    for (int i=0;i<8 && glGetError()!=GL_NO_ERROR;++i) {}
    glReadPixels(0,0,(GLsizei)width,(GLsizei)height,GL_RGBA,GL_UNSIGNED_BYTE,gl.rgba);
    GLenum error=glGetError();
    if (es3) {
        gl.read_buffer((GLenum)read_buffer); glPixelStorei(GL_PACK_ROW_LENGTH,row);
        glPixelStorei(GL_PACK_SKIP_PIXELS,skip_pixels); glPixelStorei(GL_PACK_SKIP_ROWS,skip_rows);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,(GLuint)pack);
    }
    glPixelStorei(GL_PACK_ALIGNMENT,align); glBindFramebuffer(target,(GLuint)previous_fbo);
    if (error!=GL_NO_ERROR) return false;
    for (unsigned y=0;y<height;++y) {
        unsigned source_y=gl.cb.bottom_left_origin ? height-1-y : y;
        const uint8_t *p=gl.rgba+(size_t)source_y*width*4;
        uint32_t *dest=xrgb+(size_t)y*width;
        for (unsigned x=0;x<width;++x,p+=4)
            dest[x]=((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];
    }
    return true;
}
