#ifndef ELSEA_X86_64_KEYBOARD64_H
#define ELSEA_X86_64_KEYBOARD64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* HID Keycodes (Usage IDs for Keyboard/Keypad Page 0x07) */
#define HID_KEY_NONE         0x00
#define HID_KEY_ERR_OVF      0x01
#define HID_KEY_A            0x04
#define HID_KEY_Z            0x1D
#define HID_KEY_1            0x1E
#define HID_KEY_9            0x26
#define HID_KEY_0            0x27
#define HID_KEY_ENTER        0x28
#define HID_KEY_ESC          0x29
#define HID_KEY_BACKSPACE    0x2A
#define HID_KEY_TAB          0x2B
#define HID_KEY_SPACE        0x2C
#define HID_KEY_MINUS        0x2D
#define HID_KEY_EQUAL        0x2E
#define HID_KEY_LEFTBRACE    0x2F
#define HID_KEY_RIGHTBRACE   0x30
#define HID_KEY_BACKSLASH    0x31
#define HID_KEY_SEMICOLON    0x33
#define HID_KEY_APOSTROPHE   0x34
#define HID_KEY_GRAVE        0x35
#define HID_KEY_COMMA        0x36
#define HID_KEY_DOT          0x37
#define HID_KEY_SLASH        0x38
#define HID_KEY_CAPSLOCK     0x39
#define HID_KEY_F1           0x3A
#define HID_KEY_F12          0x45
#define HID_KEY_PRINTSCREEN  0x46
#define HID_KEY_SCROLLLOCK   0x47
#define HID_KEY_PAUSE        0x48
#define HID_KEY_INSERT       0x49
#define HID_KEY_HOME         0x4A
#define HID_KEY_PAGEUP       0x4B
#define HID_KEY_DELETE       0x4C
#define HID_KEY_END          0x4D
#define HID_KEY_PAGEDOWN     0x4E
#define HID_KEY_RIGHT        0x4F
#define HID_KEY_LEFT         0x50
#define HID_KEY_DOWN         0x51
#define HID_KEY_UP           0x52
#define HID_KEY_NUMLOCK      0x53

/* HID Modifier byte bitmasks */
#define HID_MOD_LCTRL        (1 << 0)
#define HID_MOD_LSHIFT       (1 << 1)
#define HID_MOD_LALT         (1 << 2)
#define HID_MOD_LGUI         (1 << 3)
#define HID_MOD_RCTRL        (1 << 4)
#define HID_MOD_RSHIFT       (1 << 5)
#define HID_MOD_RALT         (1 << 6)
#define HID_MOD_RGUI         (1 << 7)

typedef struct {
    uint32_t connected_devices;
    uint32_t reports_received;
    uint32_t key_press_events;
    uint32_t key_release_events;
    uint32_t invalid_reports;
    bool     caps_lock;
    bool     num_lock;
    bool     scroll_lock;
    uint32_t active_modifiers;
} kbd64_stats_t;

void kbd64_init(void);
void kbd64_device_connected(void);
void kbd64_device_disconnected(void);
void kbd64_process_report(uint32_t dev_id, const uint8_t* report, size_t len);
char kbd64_translate_scancode(uint8_t hid_code, bool shift, bool caps);
const kbd64_stats_t* kbd64_get_stats(void);
void kbd64_test(void);

#endif /* ELSEA_X86_64_KEYBOARD64_H */

