#include "hid_parser.h"
#include "../../serial64.h"
#include <string.h>

static int32_t extract_signed_value(const uint8_t* data, uint8_t size) {
    if (size == 1) {
        return (int8_t)data[0];
    } else if (size == 2) {
        return (int16_t)(data[0] | ((uint16_t)data[1] << 8));
    } else if (size == 4) {
        return (int32_t)(data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24));
    }
    return 0;
}

static uint32_t extract_unsigned_value(const uint8_t* data, uint8_t size) {
    if (size == 1) {
        return data[0];
    } else if (size == 2) {
        return (uint32_t)(data[0] | ((uint32_t)data[1] << 8));
    } else if (size == 4) {
        return (uint32_t)(data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24));
    }
    return 0;
}

int hid_parse_report_descriptor(const uint8_t* desc, size_t length, hid_report_info_t* out_info) {
    if (!desc || length == 0 || !out_info) {
        return -1;
    }

    if (length > HID_PARSER_MAX_SIZE) {
        length = HID_PARSER_MAX_SIZE;
    }

    memset(out_info, 0, sizeof(*out_info));

    uint32_t current_usage_page = 0;
    uint32_t report_size = 0;
    uint32_t report_count = 0;
    uint32_t depth = 0;

    size_t i = 0;
    while (i < length) {
        uint8_t prefix = desc[i];

        /* Check for Long Item (0xFE) - not supported in HID short parser */
        if (prefix == 0xFE) {
            if (i + 2 >= length) return -2;
            uint8_t data_size = desc[i + 1];
            i += 3 + data_size;
            continue;
        }

        uint8_t size_code = prefix & 0x03;
        uint8_t bType     = (prefix >> 2) & 0x03;
        uint8_t bTag      = (prefix >> 4) & 0x0F;

        uint8_t data_len = (size_code == 3) ? 4 : size_code;

        /* Boundary check */
        if (i + 1 + data_len > length) {
            return -3; /* Truncated descriptor */
        }

        const uint8_t* data = &desc[i + 1];
        uint32_t uval = extract_unsigned_value(data, data_len);
        int32_t  sval = extract_signed_value(data, data_len);

        if (bType == HID_ITEM_TYPE_MAIN) {
            switch (bTag) {
                case HID_MAIN_COLLECTION:
                    depth++;
                    if (depth > HID_PARSER_MAX_DEPTH) {
                        return -4; /* Exceeded maximum collection nesting depth */
                    }
                    out_info->collection_count++;
                    if (depth > out_info->max_collection_depth) {
                        out_info->max_collection_depth = depth;
                    }
                    break;

                case HID_MAIN_END_COLLECTION:
                    if (depth == 0) {
                        return -5; /* Unmatched End Collection */
                    }
                    depth--;
                    break;

                case HID_MAIN_INPUT:
                    /* Check bits */
                    out_info->report_size_bits += (report_size * report_count);
                    break;

                case HID_MAIN_OUTPUT:
                case HID_MAIN_FEATURE:
                    break;

                default:
                    break;
            }
        } else if (bType == HID_ITEM_TYPE_GLOBAL) {
            switch (bTag) {
                case HID_GLOBAL_USAGE_PAGE:
                    current_usage_page = uval;
                    out_info->usage_page = uval;
                    break;

                case HID_GLOBAL_LOGICAL_MIN:
                    out_info->logical_min = sval;
                    break;

                case HID_GLOBAL_LOGICAL_MAX:
                    out_info->logical_max = sval;
                    break;

                case HID_GLOBAL_REPORT_SIZE:
                    report_size = uval;
                    break;

                case HID_GLOBAL_REPORT_COUNT:
                    report_count = uval;
                    break;

                case HID_GLOBAL_REPORT_ID:
                    out_info->has_report_id = true;
                    out_info->report_id = (uint8_t)uval;
                    break;

                default:
                    break;
            }
        } else if (bType == HID_ITEM_TYPE_LOCAL) {
            switch (bTag) {
                case HID_LOCAL_USAGE:
                    if (current_usage_page == HID_UP_GENERIC_DESKTOP) {
                        if (uval == HID_USAGE_KEYBOARD) out_info->is_keyboard = true;
                        if (uval == HID_USAGE_MOUSE || uval == HID_USAGE_POINTER) out_info->is_mouse = true;
                        if (uval == HID_USAGE_X) out_info->has_x = true;
                        if (uval == HID_USAGE_Y) out_info->has_y = true;
                        if (uval == HID_USAGE_WHEEL) out_info->has_wheel = true;
                    } else if (current_usage_page == HID_UP_BUTTON) {
                        out_info->button_count++;
                    }
                    break;

                case HID_LOCAL_USAGE_MIN:
                case HID_LOCAL_USAGE_MAX:
                    if (current_usage_page == HID_UP_BUTTON) {
                        out_info->button_count++;
                    }
                    break;

                default:
                    break;
            }
        }

        i += 1 + data_len;
    }

    if (depth != 0) {
        return -6; /* Unclosed collection */
    }

    out_info->valid = true;
    return 0;
}

void hid_parser_test(void) {
    serial64_print("[TEST-HID-PARSER] Running Bounded HID Report Descriptor Parser Tests...\n");

    /* 1. Standard Boot Keyboard Report Descriptor */
    static const uint8_t kbd_desc[] = {
        0x05, 0x01,       /* Usage Page (Generic Desktop) */
        0x09, 0x06,       /* Usage (Keyboard) */
        0xA1, 0x01,       /* Collection (Application) */
        0x05, 0x07,       /*   Usage Page (Key Codes) */
        0x19, 0xE0,       /*   Usage Minimum (224) */
        0x29, 0xE7,       /*   Usage Maximum (231) */
        0x15, 0x00,       /*   Logical Minimum (0) */
        0x25, 0x01,       /*   Logical Maximum (1) */
        0x75, 0x01,       /*   Report Size (1) */
        0x95, 0x08,       /*   Report Count (8) */
        0x81, 0x02,       /*   Input (Data, Variable, Absolute) */
        0x95, 0x01,       /*   Report Count (1) */
        0x75, 0x08,       /*   Report Size (8) */
        0x81, 0x01,       /*   Input (Constant) */
        0x95, 0x06,       /*   Report Count (6) */
        0x75, 0x08,       /*   Report Size (8) */
        0x15, 0x00,       /*   Logical Minimum (0) */
        0x25, 0x65,       /*   Logical Maximum (101) */
        0x05, 0x07,       /*   Usage Page (Key Codes) */
        0x19, 0x00,       /*   Usage Minimum (0) */
        0x29, 0x65,       /*   Usage Maximum (101) */
        0x81, 0x00,       /*   Input (Data, Array) */
        0xC0              /* End Collection */
    };

    hid_report_info_t info;
    int rc1 = hid_parse_report_descriptor(kbd_desc, sizeof(kbd_desc), &info);
    if (rc1 == 0 && info.is_keyboard && info.max_collection_depth == 1) {
        serial64_print("[TEST-HID-PARSER 1] PASS: Valid Boot Keyboard Report Descriptor decoded\n");
    } else {
        serial64_printf("[TEST-HID-PARSER 1] FAIL: kbd rc=%d, kbd=%d\n", rc1, info.is_keyboard);
    }

    /* 2. Standard Boot Mouse Report Descriptor with Wheel */
    static const uint8_t mouse_desc[] = {
        0x05, 0x01,       /* Usage Page (Generic Desktop) */
        0x09, 0x02,       /* Usage (Mouse) */
        0xA1, 0x01,       /* Collection (Application) */
        0x09, 0x01,       /*   Usage (Pointer) */
        0xA1, 0x00,       /*   Collection (Physical) */
        0x05, 0x09,       /*     Usage Page (Buttons) */
        0x19, 0x01,       /*     Usage Minimum (1) */
        0x29, 0x03,       /*     Usage Maximum (3) */
        0x15, 0x00,       /*     Logical Minimum (0) */
        0x25, 0x01,       /*     Logical Maximum (1) */
        0x95, 0x03,       /*     Report Count (3) */
        0x75, 0x01,       /*     Report Size (1) */
        0x81, 0x02,       /*     Input (Data, Variable, Absolute) */
        0x95, 0x01,       /*     Report Count (1) */
        0x75, 0x05,       /*     Report Size (5) */
        0x81, 0x01,       /*     Input (Constant) */
        0x05, 0x01,       /*     Usage Page (Generic Desktop) */
        0x09, 0x30,       /*     Usage (X) */
        0x09, 0x31,       /*     Usage (Y) */
        0x09, 0x38,       /*     Usage (Wheel) */
        0x15, 0x81,       /*     Logical Minimum (-127) */
        0x25, 0x7F,       /*     Logical Maximum (127) */
        0x75, 0x08,       /*     Report Size (8) */
        0x95, 0x03,       /*     Report Count (3) */
        0x81, 0x06,       /*     Input (Data, Variable, Relative) */
        0xC0,             /*   End Collection */
        0xC0              /* End Collection */
    };

    int rc2 = hid_parse_report_descriptor(mouse_desc, sizeof(mouse_desc), &info);
    if (rc2 == 0 && info.is_mouse && info.has_x && info.has_y && info.has_wheel) {
        serial64_print("[TEST-HID-PARSER 2] PASS: Valid Boot Mouse Report Descriptor with X/Y/Wheel decoded\n");
    } else {
        serial64_printf("[TEST-HID-PARSER 2] FAIL: mouse rc=%d, mouse=%d\n", rc2, info.is_mouse);
    }

    /* 3. Rejection of Excessive Nesting Depth (> 8) */
    static const uint8_t deep_desc[] = {
        0xA1, 0x01, 0xA1, 0x01, 0xA1, 0x01, 0xA1, 0x01,
        0xA1, 0x01, 0xA1, 0x01, 0xA1, 0x01, 0xA1, 0x01,
        0xA1, 0x01 /* 9th level */
    };
    int rc3 = hid_parse_report_descriptor(deep_desc, sizeof(deep_desc), &info);
    if (rc3 == -4) {
        serial64_print("[TEST-HID-PARSER 3] PASS: Safely rejected excessive collection nesting depth (>8)\n");
    } else {
        serial64_printf("[TEST-HID-PARSER 3] FAIL: Expected -4, got %d\n", rc3);
    }

    /* 4. Rejection of Truncated Descriptor */
    static const uint8_t trunc_desc[] = {
        0x05, 0x01, 0x09 /* Missing byte for 0x09 (size 1) */
    };
    int rc4 = hid_parse_report_descriptor(trunc_desc, sizeof(trunc_desc), &info);
    if (rc4 == -3) {
        serial64_print("[TEST-HID-PARSER 4] PASS: Safely rejected truncated descriptor item\n");
    } else {
        serial64_printf("[TEST-HID-PARSER 4] FAIL: Expected -3, got %d\n", rc4);
    }

    /* 5. Rejection of Unclosed Collection */
    static const uint8_t unclosed_desc[] = {
        0x05, 0x01, 0x09, 0x02, 0xA1, 0x01 /* No End Collection */
    };
    int rc5 = hid_parse_report_descriptor(unclosed_desc, sizeof(unclosed_desc), &info);
    if (rc5 == -6) {
        serial64_print("[TEST-HID-PARSER 5] PASS: Safely rejected unclosed collection\n");
    } else {
        serial64_printf("[TEST-HID-PARSER 5] FAIL: Expected -6, got %d\n", rc5);
    }
}
