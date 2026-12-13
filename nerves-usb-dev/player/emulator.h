#pragma once
#include <stdbool.h>
#include <stdint.h>

#define WIDTH 160
#define HEIGHT 144
enum { A = 1, B = 2, SELECT = 4, START = 8, RIGHT = 16, LEFT = 32, UP = 64, DOWN = 128, X = 256, Y = 512, L = 1024, R = 2048,
       L2 = 4096, R2 = 8192 };
extern uint8_t screen[HEIGHT][WIDTH];
bool game_open(const char *path);
bool game_frame(uint16_t pressed, int pcm_fd);
void game_close(void);
