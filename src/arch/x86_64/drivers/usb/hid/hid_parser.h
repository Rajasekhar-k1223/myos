#ifndef ELSEA_X86_64_HID_PARSER_H
#define ELSEA_X86_64_HID_PARSER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define HID_PARSER_MAX_DEPTH      8
#define HID_PARSER_MAX_SIZE       512
#define HID_PARSER_MAX_USAGES     16

/* Short Item Types */
#define HID_ITEM_TYPE_MAIN        0
#define HID_ITEM_TYPE_GLOBAL      1
#define HID_ITEM_TYPE_LOCAL       2

/* Main Item Tags */
#define HID_MAIN_INPUT            0x08
#define HID_MAIN_OUTPUT           0x09
#define HID_MAIN_FEATURE          0x0B
#define HID_MAIN_COLLECTION       0x0A
#define HID_MAIN_END_COLLECTION   0x0C

/* Global Item Tags */
#define HID_GLOBAL_USAGE_PAGE     0x00
#define HID_GLOBAL_LOGICAL_MIN    0x01
#define HID_GLOBAL_LOGICAL_MAX    0x02
#define HID_GLOBAL_REPORT_SIZE    0x07
#define HID_GLOBAL_REPORT_ID      0x08
#define HID_GLOBAL_REPORT_COUNT   0x09

/* Local Item Tags */
#define HID_LOCAL_USAGE           0x00
#define HID_LOCAL_USAGE_MIN       0x01
#define HID_LOCAL_USAGE_MAX       0x02

/* Standard Usage Pages */
#define HID_UP_GENERIC_DESKTOP    0x01
#define HID_UP_KEYBOARD           0x07
#define HID_UP_LEDS               0x08
#define HID_UP_BUTTON             0x09

/* Generic Desktop Usages */
#define HID_USAGE_POINTER         0x01
#define HID_USAGE_MOUSE           0x02
#define HID_USAGE_JOYSTICK        0x04
#define HID_USAGE_GAMEPAD         0x05
#define HID_USAGE_KEYBOARD        0x06
#define HID_USAGE_KEYPAD          0x07
#define HID_USAGE_X               0x30
#define HID_USAGE_Y               0x31
#define HID_USAGE_WHEEL           0x38

typedef struct {
    bool     valid;
    bool     is_keyboard;
    bool     is_mouse;
    bool     has_report_id;
    uint8_t  report_id;
    uint32_t report_size_bits;
    uint32_t collection_count;
    uint32_t max_collection_depth;
    uint32_t usage_page;
    int32_t  logical_min;
    int32_t  logical_max;
    bool     has_x;
    bool     has_y;
    bool     has_wheel;
    uint32_t button_count;
} hid_report_info_t;

int  hid_parse_report_descriptor(const uint8_t* desc, size_t length, hid_report_info_t* out_info);
void hid_parser_test(void);

#endif /* ELSEA_X86_64_HID_PARSER_H */

