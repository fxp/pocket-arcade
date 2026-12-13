#pragma once
#include <stdint.h>
#include <stddef.h>
void scores_open(const char *rom_path);
void scores_gb(const uint8_t *wram,const uint8_t *vram,const uint8_t *sram,size_t ram_size);
void scores_retro(const uint8_t *ram,size_t size);
