#pragma once
#include <stdbool.h>
#include "platform.h"
#include <stdint.h>
bool retro_open(enum platform_id id, const char *path);
bool retro_open_card(const char *library, const char *path, const char *bios_directory,
                     const char *saves, const char *save_id, bool write_sram);
void retro_discard_video(bool discard);
void retro_use_panel(bool enabled);
bool retro_frame_on_panel(void);
unsigned retro_video_count(void);
double retro_fps(void);
float retro_aspect(void);
unsigned retro_rotation(void);
bool retro_requested_exit(void);
void retro_card_stick(int16_t x,int16_t y);
void retro_close(void);
void retro_frame(uint16_t held,int audio_fd);
const uint32_t *retro_picture(unsigned *width,unsigned *height);
enum platform_id retro_platform(void);
