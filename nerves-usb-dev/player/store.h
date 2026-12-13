#pragma once
#include <stdbool.h>
#include <stdint.h>
void store_open(void);
bool open_card_menu(void);
bool store_tick(uint16_t pressed, bool home);
