#ifndef ELSEA_X86_64_INPUT64_H
#define ELSEA_X86_64_INPUT64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../drivers/ps2_64.h" /* for elsea_input_event_t backward compatibility */

#define INPUT_QUEUE_SIZE 256
#define INPUT_MAX_DEVICES 16

/* Unified Input Event Types */
typedef enum {
    INPUT_EVENT_KEY_DOWN = 1,
    INPUT_EVENT_KEY_UP = 2,
    INPUT_EVENT_MOUSE_MOVE = 3,
    INPUT_EVENT_MOUSE_BUTTON_DOWN = 4,
    INPUT_EVENT_MOUSE_BUTTON_UP = 5,
    INPUT_EVENT_MOUSE_WHEEL = 6
} input_event_type_t;

/* Modifier Flags */
#define INPUT_MOD_LCTRL     (1 << 0)
#define INPUT_MOD_LSHIFT    (1 << 1)
#define INPUT_MOD_LALT      (1 << 2)
#define INPUT_MOD_LGUI      (1 << 3)
#define INPUT_MOD_RCTRL     (1 << 4)
#define INPUT_MOD_RSHIFT    (1 << 5)
#define INPUT_MOD_RALT      (1 << 6)
#define INPUT_MOD_RGUI      (1 << 7)
#define INPUT_MOD_CAPSLOCK  (1 << 8)
#define INPUT_MOD_NUMLOCK   (1 << 9)

/* Mouse Buttons Mask */
#define MOUSE_BTN_LEFT      (1 << 0)
#define MOUSE_BTN_RIGHT     (1 << 1)
#define MOUSE_BTN_MIDDLE    (1 << 2)
#define MOUSE_BTN_SIDE      (1 << 3)
#define MOUSE_BTN_EXTRA     (1 << 4)

/* Unified Input Event Structure */
typedef struct {
    uint64_t           timestamp;
    uint32_t           device_id;
    input_event_type_t type;
    int32_t            code;      /* Keycode or character */
    int32_t            value_x;   /* Mouse absolute/relative X */
    int32_t            value_y;   /* Mouse absolute/relative Y */
    uint32_t           modifiers; /* Bitmask of INPUT_MOD_* */
} input_event_t;

/* Device Registration Info */
typedef enum {
    INPUT_DEV_KEYBOARD,
    INPUT_DEV_MOUSE,
    INPUT_DEV_TOUCHPAD,
    INPUT_DEV_GENERIC
} input_device_type_t;

typedef struct {
    uint32_t            device_id;
    char                name[32];
    input_device_type_t type;
    bool                active;
    uint32_t            events_generated;
} input_device_t;

/* Statistics */
typedef struct {
    uint32_t events_processed;
    uint32_t queue_overflows;
    uint32_t dropped_events;
    uint32_t key_down_events;
    uint32_t key_up_events;
    uint32_t mouse_move_events;
    uint32_t mouse_button_events;
    uint32_t mouse_wheel_events;
} input_stats_t;

/* Functions */
void input64_init(uint32_t screen_width, uint32_t screen_height);
void input64_set_screen_bounds(uint32_t width, uint32_t height);
int  input64_register_device(const char* name, input_device_type_t type);
void input64_unregister_device(int device_id);

void input64_push_event(const input_event_t* ev);
bool input64_pop_event(input_event_t* out_ev);
bool input64_pop_legacy(elsea_input_event_t* out_ev);

void input64_get_mouse_state(int32_t* out_x, int32_t* out_y, uint8_t* out_btns);
void input64_update_mouse_relative(uint32_t dev_id, int32_t dx, int32_t dy, int32_t wheel, uint8_t btns);
void input64_update_mouse_absolute(uint32_t dev_id, int32_t x, int32_t y, uint8_t btns);
void input64_push_key(uint32_t dev_id, bool pressed, uint32_t keycode, char ascii, uint32_t modifiers);

const input_stats_t* input64_get_stats(void);
void input64_print_diagnostics(void);

#endif /* ELSEA_X86_64_INPUT64_H */

