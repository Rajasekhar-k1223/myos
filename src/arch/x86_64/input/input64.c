#include "input64.h"
#include "../drivers/serial64.h"
#include <string.h>

static input_event_t  s_queue[INPUT_QUEUE_SIZE];
static volatile uint32_t s_q_head = 0;
static volatile uint32_t s_q_tail = 0;
static volatile uint32_t s_q_count = 0;

static input_device_t s_devices[INPUT_MAX_DEVICES];
static input_stats_t  s_stats;

static int32_t  s_mouse_x = 640;
static int32_t  s_mouse_y = 400;
static uint8_t  s_mouse_btns = 0;
static uint32_t s_screen_w = 1280;
static uint32_t s_screen_h = 800;

void input64_init(uint32_t screen_width, uint32_t screen_height) {
    s_screen_w = (screen_width > 0) ? screen_width : 1280;
    s_screen_h = (screen_height > 0) ? screen_height : 800;
    s_mouse_x = s_screen_w / 2;
    s_mouse_y = s_screen_h / 2;
    s_mouse_btns = 0;

    s_q_head = 0;
    s_q_tail = 0;
    s_q_count = 0;

    memset(s_devices, 0, sizeof(s_devices));
    memset(&s_stats, 0, sizeof(s_stats));

    serial64_printf("[INPUT64] Subsystem initialized. Screen geometry: %dx%d, Queue: %d entries.\n",
                    s_screen_w, s_screen_h, INPUT_QUEUE_SIZE);
}

void input64_set_screen_bounds(uint32_t width, uint32_t height) {
    if (width > 0 && height > 0) {
        s_screen_w = width;
        s_screen_h = height;
    }
}

int input64_register_device(const char* name, input_device_type_t type) {
    for (int i = 0; i < INPUT_MAX_DEVICES; i++) {
        if (!s_devices[i].active) {
            s_devices[i].device_id = (uint32_t)(i + 1);
            strncpy(s_devices[i].name, name ? name : "Generic Input", sizeof(s_devices[i].name) - 1);
            s_devices[i].type = type;
            s_devices[i].active = true;
            s_devices[i].events_generated = 0;
            serial64_printf("[INPUT64] Registered device ID %d: '%s'\n", s_devices[i].device_id, s_devices[i].name);
            return (int)s_devices[i].device_id;
        }
    }
    return -1;
}

void input64_unregister_device(int device_id) {
    if (device_id <= 0 || device_id > INPUT_MAX_DEVICES) return;
    int idx = device_id - 1;
    if (s_devices[idx].active) {
        serial64_printf("[INPUT64] Unregistered device ID %d ('%s')\n", device_id, s_devices[idx].name);
        s_devices[idx].active = false;
    }
}

void input64_push_event(const input_event_t* ev) {
    if (!ev) return;

    if (s_q_count >= INPUT_QUEUE_SIZE) {
        s_stats.queue_overflows++;
        s_stats.dropped_events++;
        return;
    }

    s_queue[s_q_head] = *ev;
    s_q_head = (s_q_head + 1) % INPUT_QUEUE_SIZE;
    s_q_count++;

    if (ev->device_id > 0 && ev->device_id <= INPUT_MAX_DEVICES) {
        s_devices[ev->device_id - 1].events_generated++;
    }

    switch (ev->type) {
        case INPUT_EVENT_KEY_DOWN: s_stats.key_down_events++; break;
        case INPUT_EVENT_KEY_UP:   s_stats.key_up_events++; break;
        case INPUT_EVENT_MOUSE_MOVE: s_stats.mouse_move_events++; break;
        case INPUT_EVENT_MOUSE_BUTTON_DOWN:
        case INPUT_EVENT_MOUSE_BUTTON_UP: s_stats.mouse_button_events++; break;
        case INPUT_EVENT_MOUSE_WHEEL: s_stats.mouse_wheel_events++; break;
        default: break;
    }
    s_stats.events_processed++;
}

bool input64_pop_event(input_event_t* out_ev) {
    if (!out_ev || s_q_count == 0) return false;

    *out_ev = s_queue[s_q_tail];
    s_q_tail = (s_q_tail + 1) % INPUT_QUEUE_SIZE;
    s_q_count--;
    return true;
}

bool input64_pop_legacy(elsea_input_event_t* out_ev) {
    if (!out_ev) return false;

    input_event_t ev;
    if (!input64_pop_event(&ev)) return false;

    switch (ev.type) {
        case INPUT_EVENT_KEY_DOWN:
            out_ev->type   = EVENT_TYPE_KEY_DOWN;
            out_ev->code   = (uint32_t)ev.code;
            out_ev->param1 = (int32_t)ev.code;
            out_ev->param2 = (int32_t)ev.modifiers;
            break;

        case INPUT_EVENT_KEY_UP:
            out_ev->type   = EVENT_TYPE_KEY_UP;
            out_ev->code   = (uint32_t)ev.code;
            out_ev->param1 = (int32_t)ev.code;
            out_ev->param2 = (int32_t)ev.modifiers;
            break;

        case INPUT_EVENT_MOUSE_MOVE:
            out_ev->type   = EVENT_TYPE_MOUSE_MOVE;
            out_ev->code   = (uint32_t)s_mouse_btns;
            out_ev->param1 = ev.value_x;
            out_ev->param2 = ev.value_y;
            break;

        case INPUT_EVENT_MOUSE_BUTTON_DOWN:
        case INPUT_EVENT_MOUSE_BUTTON_UP:
            out_ev->type   = EVENT_TYPE_MOUSE_BUTTON;
            out_ev->code   = (uint32_t)s_mouse_btns;
            out_ev->param1 = ev.value_x;
            out_ev->param2 = ev.value_y;
            break;

        case INPUT_EVENT_MOUSE_WHEEL:
            out_ev->type   = EVENT_TYPE_MOUSE_MOVE;
            out_ev->code   = (uint32_t)s_mouse_btns;
            out_ev->param1 = s_mouse_x;
            out_ev->param2 = s_mouse_y;
            break;

        default:
            return false;
    }

    return true;
}

void input64_get_mouse_state(int32_t* out_x, int32_t* out_y, uint8_t* out_btns) {
    if (out_x) *out_x = s_mouse_x;
    if (out_y) *out_y = s_mouse_y;
    if (out_btns) *out_btns = s_mouse_btns;
}

void input64_update_mouse_relative(uint32_t dev_id, int32_t dx, int32_t dy, int32_t wheel, uint8_t btns) {
    int32_t nx = s_mouse_x + dx;
    int32_t ny = s_mouse_y + dy;

    if (nx < 0) nx = 0;
    if (nx >= (int32_t)s_screen_w) nx = (int32_t)s_screen_w - 1;
    if (ny < 0) ny = 0;
    if (ny >= (int32_t)s_screen_h) ny = (int32_t)s_screen_h - 1;

    bool moved = (nx != s_mouse_x || ny != s_mouse_y);
    s_mouse_x = nx;
    s_mouse_y = ny;

    uint8_t old_btns = s_mouse_btns;
    s_mouse_btns = btns;

    if (moved) {
        input_event_t ev = {
            .timestamp = 0,
            .device_id = dev_id,
            .type = INPUT_EVENT_MOUSE_MOVE,
            .code = btns,
            .value_x = s_mouse_x,
            .value_y = s_mouse_y,
            .modifiers = 0
        };
        input64_push_event(&ev);
    }

    /* Check button transitions */
    if (old_btns != btns) {
        input_event_t ev = {
            .timestamp = 0,
            .device_id = dev_id,
            .type = (btns > old_btns) ? INPUT_EVENT_MOUSE_BUTTON_DOWN : INPUT_EVENT_MOUSE_BUTTON_UP,
            .code = btns,
            .value_x = s_mouse_x,
            .value_y = s_mouse_y,
            .modifiers = 0
        };
        input64_push_event(&ev);
    }

    /* Check wheel */
    if (wheel != 0) {
        input_event_t ev = {
            .timestamp = 0,
            .device_id = dev_id,
            .type = INPUT_EVENT_MOUSE_WHEEL,
            .code = wheel,
            .value_x = s_mouse_x,
            .value_y = s_mouse_y,
            .modifiers = 0
        };
        input64_push_event(&ev);
    }
}

void input64_update_mouse_absolute(uint32_t dev_id, int32_t x, int32_t y, uint8_t btns) {
    if (x < 0) x = 0;
    if (x >= (int32_t)s_screen_w) x = (int32_t)s_screen_w - 1;
    if (y < 0) y = 0;
    if (y >= (int32_t)s_screen_h) y = (int32_t)s_screen_h - 1;

    s_mouse_x = x;
    s_mouse_y = y;

    uint8_t old_btns = s_mouse_btns;
    s_mouse_btns = btns;

    input_event_t ev = {
        .timestamp = 0,
        .device_id = dev_id,
        .type = (btns != old_btns) ?
                ((btns > old_btns) ? INPUT_EVENT_MOUSE_BUTTON_DOWN : INPUT_EVENT_MOUSE_BUTTON_UP) :
                INPUT_EVENT_MOUSE_MOVE,
        .code = btns,
        .value_x = s_mouse_x,
        .value_y = s_mouse_y,
        .modifiers = 0
    };
    input64_push_event(&ev);
}

void input64_push_key(uint32_t dev_id, bool pressed, uint32_t keycode, char ascii, uint32_t modifiers) {
    input_event_t ev = {
        .timestamp = 0,
        .device_id = dev_id,
        .type = pressed ? INPUT_EVENT_KEY_DOWN : INPUT_EVENT_KEY_UP,
        .code = ascii ? (int32_t)ascii : (int32_t)keycode,
        .value_x = (int32_t)keycode,
        .value_y = (int32_t)ascii,
        .modifiers = modifiers
    };
    input64_push_event(&ev);
}

const input_stats_t* input64_get_stats(void) {
    return &s_stats;
}

void input64_print_diagnostics(void) {
    serial64_print("\nELSEA OS – Unified Kernel Input Subsystem\n");
    serial64_print("=========================================\n");
    serial64_printf("  Events Processed:    %d\n", s_stats.events_processed);
    serial64_printf("  Queue Overflows:     %d\n", s_stats.queue_overflows);
    serial64_printf("  Dropped Events:      %d\n", s_stats.dropped_events);
    serial64_printf("  Key Down Events:     %d\n", s_stats.key_down_events);
    serial64_printf("  Key Up Events:       %d\n", s_stats.key_up_events);
    serial64_printf("  Mouse Move Events:   %d\n", s_stats.mouse_move_events);
    serial64_printf("  Mouse Button Events: %d\n", s_stats.mouse_button_events);
    serial64_printf("  Mouse Wheel Events:  %d\n", s_stats.mouse_wheel_events);
    serial64_printf("  Mouse Pointer Pos:   (%d, %d), Buttons: 0x%x\n", s_mouse_x, s_mouse_y, s_mouse_btns);
    serial64_print("=========================================\n\n");
}

