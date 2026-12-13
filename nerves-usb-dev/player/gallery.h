#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GALLERY_W 640
#define GALLERY_H 480
#define UI_INK 0x172d34
#define UI_PAPER 0xf4efdf
#define UI_MUTED 0x526b6a
#define UI_FOCUS 0xd86432

extern uint32_t gallery_image[GALLERY_H][GALLERY_W];
extern unsigned gallery_revision;
bool gallery_load(void);
void gallery_page(const char *name);
bool gallery_sprite(const char *family,const char *key,int x,int y);
bool gallery_cover(unsigned slot,const char *id,int x,int y);
void gallery_box(int x,int y,int w,int h,uint32_t color);
void gallery_border(int x,int y,int w,int h,uint32_t color,int stroke);
void gallery_text(int x,int y,const char *s,uint32_t color,int limit);
void gallery_tile(int x,int y,const char *id,const char *fallback,const char *platform,bool selected);
const char *gallery_game_id(const char *filename);
