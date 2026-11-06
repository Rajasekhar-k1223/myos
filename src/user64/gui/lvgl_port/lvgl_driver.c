#include "lvgl_driver.h"
#include "../../libelsea64.h"

#define DISP_BUF_LINES 40
static lv_color_t s_disp_buf1[1280 * DISP_BUF_LINES];
static lv_color_t s_disp_buf2[1280 * DISP_BUF_LINES];
static lv_disp_draw_buf_t s_disp_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_indev_drv_t s_mouse_indev_drv;
static lv_indev_drv_t s_kbd_indev_drv;

static int32_t s_mouse_x = 640;
static int32_t s_mouse_y = 400;
static uint8_t s_mouse_btn = 0;

int32_t mouse_get_x(void) {
    return s_mouse_x;
}

int32_t mouse_get_y(void) {
    return s_mouse_y;
}

static uint32_t s_last_key = 0;
static bool s_key_pressed = false;

static lv_indev_t* s_mouse_indev = NULL;
static lv_indev_t* s_kbd_indev = NULL;

static void disp_flush(lv_disp_drv_t* disp_drv, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    gfx_present_t req;
    req.x = (uint32_t)area->x1;
    req.y = (uint32_t)area->y1;
    req.width = w;
    req.height = h;
    req.pitch = w * 4;
    req.buffer = (const void*)color_p;

    sys_gfx_present(&req);
    lv_disp_flush_ready(disp_drv);
}

static void mouse_read(lv_indev_drv_t* indev_drv, lv_indev_data_t* data) {
    (void)indev_drv;
    data->point.x = (lv_coord_t)s_mouse_x;
    data->point.y = (lv_coord_t)s_mouse_y;
    data->state = (s_mouse_btn & 1) ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

static void keypad_read(lv_indev_drv_t* indev_drv, lv_indev_data_t* data) {
    (void)indev_drv;
    data->key = s_last_key;
    data->state = s_key_pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

void lvgl_driver_pump_events(void) {
    input_event_t ev;
    while (sys_get_event(&ev) == 1) {
        if (ev.type == EVENT_TYPE_MOUSE_MOVE) {
            s_mouse_x = ev.param1;
            s_mouse_y = ev.param2;
            s_mouse_btn = (uint8_t)ev.code;
        } else if (ev.type == EVENT_TYPE_MOUSE_BUTTON) {
            s_mouse_x = ev.param1;
            s_mouse_y = ev.param2;
            s_mouse_btn = (uint8_t)ev.code;
        } else if (ev.type == EVENT_TYPE_KEY_DOWN) {
            s_key_pressed = true;
            if (ev.code == 0x0F) {
                s_last_key = LV_KEY_NEXT; /* Tab navigation */
            } else if (ev.param1 != 0) {
                s_last_key = (uint32_t)ev.param1;
            } else if (ev.code == 0x1C) {
                s_last_key = LV_KEY_ENTER;
            } else if (ev.code == 0x0E) {
                s_last_key = LV_KEY_BACKSPACE;
            } else if (ev.code == 0x01) {
                s_last_key = LV_KEY_ESC;
            } else if (ev.code == 0x48) {
                s_last_key = LV_KEY_UP;
            } else if (ev.code == 0x50) {
                s_last_key = LV_KEY_DOWN;
            } else if (ev.code == 0x4B) {
                s_last_key = LV_KEY_LEFT;
            } else if (ev.code == 0x4D) {
                s_last_key = LV_KEY_RIGHT;
            }
        } else if (ev.type == EVENT_TYPE_KEY_UP) {
            s_key_pressed = false;
        }
    }
}

void lvgl_driver_init(uint32_t width, uint32_t height) {
    lv_init();

    lv_disp_draw_buf_init(&s_disp_draw_buf, s_disp_buf1, s_disp_buf2, 1280 * DISP_BUF_LINES);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = (lv_coord_t)width;
    s_disp_drv.ver_res = (lv_coord_t)height;
    s_disp_drv.flush_cb = disp_flush;
    s_disp_drv.draw_buf = &s_disp_draw_buf;
    lv_disp_drv_register(&s_disp_drv);

    /* Mouse input driver */
    lv_indev_drv_init(&s_mouse_indev_drv);
    s_mouse_indev_drv.type = LV_INDEV_TYPE_POINTER;
    s_mouse_indev_drv.read_cb = mouse_read;
    s_mouse_indev = lv_indev_drv_register(&s_mouse_indev_drv);

    /* Keypad input driver */
    lv_indev_drv_init(&s_kbd_indev_drv);
    s_kbd_indev_drv.type = LV_INDEV_TYPE_KEYPAD;
    s_kbd_indev_drv.read_cb = keypad_read;
    s_kbd_indev = lv_indev_drv_register(&s_kbd_indev_drv);

    s_mouse_x = (int32_t)(width / 2);
    s_mouse_y = (int32_t)(height / 2);
}

lv_indev_t* lvgl_driver_get_kbd_indev(void) {
    return s_kbd_indev;
}

lv_indev_t* lvgl_driver_get_mouse_indev(void) {
    return s_mouse_indev;
}

void lvgl_driver_poll(void) {
    lvgl_driver_pump_events();
    lv_timer_handler();
}

int32_t lvgl_driver_get_mouse_x(void) {
    return s_mouse_x;
}

int32_t lvgl_driver_get_mouse_y(void) {
    return s_mouse_y;
}
