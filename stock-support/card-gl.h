#ifndef POCKET_CARD_GL_H
#define POCKET_CARD_GL_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "vendor/fceumm/libretro.h"

/* Call the functions on the core's render thread, for one core per process. */
bool card_gl_setup(struct retro_hw_render_callback *request);
bool card_gl_create(unsigned max_width, unsigned max_height);
bool card_gl_read(unsigned width, unsigned height, uint32_t *xrgb, size_t capacity_pixels);
bool card_gl_present(unsigned width, unsigned height);
void card_gl_release(void);
#endif
