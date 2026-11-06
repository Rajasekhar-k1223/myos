#ifndef ELSEA_USER64_LVGL_DRIVER_H
#define ELSEA_USER64_LVGL_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include "lvgl.h"

void lvgl_driver_init(uint32_t width, uint32_t height);
void lvgl_driver_poll(void);
void lvgl_driver_pump_events(void);
int32_t lvgl_driver_get_mouse_x(void);
int32_t lvgl_driver_get_mouse_y(void);

lv_indev_t* lvgl_driver_get_kbd_indev(void);
lv_indev_t* lvgl_driver_get_mouse_indev(void);

#endif /* ELSEA_USER64_LVGL_DRIVER_H */

