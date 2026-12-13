/* Exercise the same libretro callbacks as an external core on a real EGL implementation. */
#include "card-gl.h"
#include <GLES3/gl3.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct retro_hw_render_callback hw;
static unsigned resets, destroys;
static void reset(void) {
    ++resets;
    assert(hw.get_proc_address("glClear")!=NULL);
    assert(hw.get_current_framebuffer()!=0);
}
static void destroy(void) {
    ++destroys;
    assert(hw.get_current_framebuffer()!=0);
}
static void exercise(enum retro_hw_context_type api,bool flip) {
    unsigned old_resets=resets,old_destroys=destroys;
    hw=(struct retro_hw_render_callback){.context_type=api,.depth=true,.stencil=true,
        .context_reset=reset,.context_destroy=destroy,.bottom_left_origin=flip};
    assert(card_gl_setup(&hw));
    assert(hw.get_current_framebuffer()==0 && resets==old_resets);
    assert(card_gl_create(8,8)); assert(resets==old_resets+1);
    GLuint id=(GLuint)hw.get_current_framebuffer();
    glBindFramebuffer(GL_FRAMEBUFFER,id);
    glDisable(GL_SCISSOR_TEST); glClearColor(1,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST); glScissor(0,1,4,1);
    glClearColor(0,0,1,1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    GLuint pack=0;
    if (api==RETRO_HW_CONTEXT_OPENGLES3) {
        glReadBuffer(GL_NONE); glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
        glGenBuffers(1,&pack); glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
        glBufferData(GL_PIXEL_PACK_BUFFER,128,NULL,GL_STREAM_READ);
        glPixelStorei(GL_PACK_ROW_LENGTH,6); glPixelStorei(GL_PACK_SKIP_PIXELS,2);
        glPixelStorei(GL_PACK_SKIP_ROWS,1);
    } else glBindFramebuffer(GL_FRAMEBUFFER,0);
    glPixelStorei(GL_PACK_ALIGNMENT,8);
    uint32_t pixels[8]={0};
    assert(!card_gl_read(4,2,pixels,7));
    assert(!card_gl_read(9,2,pixels,8));
    assert(card_gl_read(4,2,pixels,8));
    for (int i=0;i<8;++i)
        assert(pixels[i]==(((i<4)!=flip) ? 0xff0000u : 0x0000ffu));
    GLint value;
    glGetIntegerv(GL_PACK_ALIGNMENT,&value); assert(value==8);
    if (pack) {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&value); assert(value==0);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&value); assert((GLuint)value==id);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&value); assert((GLuint)value==pack);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&value); assert(value==6);
        glGetIntegerv(GL_PACK_SKIP_PIXELS,&value); assert(value==2);
        glGetIntegerv(GL_PACK_SKIP_ROWS,&value); assert(value==1);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,id);
        glGetIntegerv(GL_READ_BUFFER,&value); assert(value==GL_NONE);
        glDeleteBuffers(1,&pack);
    }
    card_gl_release(); card_gl_release();
    assert(destroys==old_destroys+1);
    assert(!card_gl_read(4,2,pixels,8));
}

int main(int argc,char **argv) {
    bool only_es2=argc==2 && !strcmp(argv[1],"--es2-only");
    hw=(struct retro_hw_render_callback){.context_type=RETRO_HW_CONTEXT_VULKAN,.context_reset=reset};
    assert(!card_gl_setup(&hw));
    exercise(RETRO_HW_CONTEXT_OPENGLES2,false);
    exercise(only_es2?RETRO_HW_CONTEXT_OPENGLES2:RETRO_HW_CONTEXT_OPENGLES3,true);
    hw.context_type=RETRO_HW_CONTEXT_OPENGLES2;
    assert(card_gl_setup(&hw)); assert(!card_gl_create(0,2)); card_gl_release();
    assert(resets==2 && destroys==2);
    puts(only_es2 ? "ES2-only color, origin, alignment and lifecycle passed." :
        "GLES2/GLES3 color, origin, pack state, callbacks and failed creation passed.");
    return 0;
}
