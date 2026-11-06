#pragma once

#include <stdint.h>
void mouse_init(void);
int32_t mouse_get_x(void);
int32_t mouse_get_y(void);
uint8_t mouse_get_buttons(void);
void mouse_set_state(int x, int y, uint8_t btns);
