#pragma once
#include "emulator.h"
bool library_open(const char *directory);
bool library_tick(uint16_t held, bool home, int pcm_fd);
void library_close(void);
