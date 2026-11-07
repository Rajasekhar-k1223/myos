#include "keyboard64.h"
#include "../../../input/input64.h"
#include "../../serial64.h"
#include <string.h>

static kbd64_stats_t s_stats;
static uint8_t       s_prev_keys[6] = {0};
static uint8_t       s_prev_mods = 0;

/* Base US Table (Unshifted) */
static const char s_us_base[256] = {
    [HID_KEY_A] = 'a', [HID_KEY_A+1] = 'b', [HID_KEY_A+2] = 'c', [HID_KEY_A+3] = 'd',
    [HID_KEY_A+4] = 'e', [HID_KEY_A+5] = 'f', [HID_KEY_A+6] = 'g', [HID_KEY_A+7] = 'h',
    [HID_KEY_A+8] = 'i', [HID_KEY_A+9] = 'j', [HID_KEY_A+10] = 'k', [HID_KEY_A+11] = 'l',
    [HID_KEY_A+12] = 'm', [HID_KEY_A+13] = 'n', [HID_KEY_A+14] = 'o', [HID_KEY_A+15] = 'p',
    [HID_KEY_A+16] = 'q', [HID_KEY_A+17] = 'r', [HID_KEY_A+18] = 's', [HID_KEY_A+19] = 't',
    [HID_KEY_A+20] = 'u', [HID_KEY_A+21] = 'v', [HID_KEY_A+22] = 'w', [HID_KEY_A+23] = 'x',
    [HID_KEY_A+24] = 'y', [HID_KEY_Z] = 'z',
    [HID_KEY_1] = '1', [HID_KEY_1+1] = '2', [HID_KEY_1+2] = '3', [HID_KEY_1+3] = '4',
    [HID_KEY_1+4] = '5', [HID_KEY_1+5] = '6', [HID_KEY_1+6] = '7', [HID_KEY_1+7] = '8',
    [HID_KEY_9] = '9', [HID_KEY_0] = '0',
    [HID_KEY_ENTER] = '\n', [HID_KEY_ESC] = 0x1B, [HID_KEY_BACKSPACE] = '\b',
    [HID_KEY_TAB] = '\t', [HID_KEY_SPACE] = ' ',
    [HID_KEY_MINUS] = '-', [HID_KEY_EQUAL] = '=', [HID_KEY_LEFTBRACE] = '[',
    [HID_KEY_RIGHTBRACE] = ']', [HID_KEY_BACKSLASH] = '\\', [HID_KEY_SEMICOLON] = ';',
    [HID_KEY_APOSTROPHE] = '\'', [HID_KEY_GRAVE] = '`', [HID_KEY_COMMA] = ',',
    [HID_KEY_DOT] = '.', [HID_KEY_SLASH] = '/'
};

/* Shifted US Table */
static const char s_us_shift[256] = {
    [HID_KEY_A] = 'A', [HID_KEY_A+1] = 'B', [HID_KEY_A+2] = 'C', [HID_KEY_A+3] = 'D',
    [HID_KEY_A+4] = 'E', [HID_KEY_A+5] = 'F', [HID_KEY_A+6] = 'G', [HID_KEY_A+7] = 'H',
    [HID_KEY_A+8] = 'I', [HID_KEY_A+9] = 'J', [HID_KEY_A+10] = 'K', [HID_KEY_A+11] = 'L',
    [HID_KEY_A+12] = 'M', [HID_KEY_A+13] = 'N', [HID_KEY_A+14] = 'O', [HID_KEY_A+15] = 'P',
    [HID_KEY_A+16] = 'Q', [HID_KEY_A+17] = 'R', [HID_KEY_A+18] = 'S', [HID_KEY_A+19] = 'T',
    [HID_KEY_A+20] = 'U', [HID_KEY_A+21] = 'V', [HID_KEY_A+22] = 'W', [HID_KEY_A+23] = 'X',
    [HID_KEY_A+24] = 'Y', [HID_KEY_Z] = 'Z',
    [HID_KEY_1] = '!', [HID_KEY_1+1] = '@', [HID_KEY_1+2] = '#', [HID_KEY_1+3] = '$',
    [HID_KEY_1+4] = '%', [HID_KEY_1+5] = '^', [HID_KEY_1+6] = '&', [HID_KEY_1+7] = '*',
    [HID_KEY_9] = '(', [HID_KEY_0] = ')',
    [HID_KEY_ENTER] = '\n', [HID_KEY_ESC] = 0x1B, [HID_KEY_BACKSPACE] = '\b',
    [HID_KEY_TAB] = '\t', [HID_KEY_SPACE] = ' ',
    [HID_KEY_MINUS] = '_', [HID_KEY_EQUAL] = '+', [HID_KEY_LEFTBRACE] = '{',
    [HID_KEY_RIGHTBRACE] = '}', [HID_KEY_BACKSLASH] = '|', [HID_KEY_SEMICOLON] = ':',
    [HID_KEY_APOSTROPHE] = '"', [HID_KEY_GRAVE] = '~', [HID_KEY_COMMA] = '<',
    [HID_KEY_DOT] = '>', [HID_KEY_SLASH] = '?'
};

void kbd64_init(void) {
    memset(&s_stats, 0, sizeof(s_stats));
    memset(s_prev_keys, 0, sizeof(s_prev_keys));
    s_prev_mods = 0;
    serial64_print("[KBD64] USB HID Keyboard driver initialized.\n");
}

void kbd64_device_connected(void) {
    s_stats.connected_devices++;
    serial64_printf("[KBD64] Keyboard connected. Active count: %d\n", s_stats.connected_devices);
}

void kbd64_device_disconnected(void) {
    if (s_stats.connected_devices > 0) {
        s_stats.connected_devices--;
    }
    serial64_printf("[KBD64] Keyboard disconnected. Active count: %d\n", s_stats.connected_devices);
}

char kbd64_translate_scancode(uint8_t hid_code, bool shift, bool caps) {
    if (hid_code >= HID_KEY_A && hid_code <= HID_KEY_Z) {
        bool uppercase = shift ^ caps;
        return uppercase ? ('A' + (hid_code - HID_KEY_A)) : ('a' + (hid_code - HID_KEY_A));
    }

    if (shift) {
        return s_us_shift[hid_code];
    }
    return s_us_base[hid_code];
}

static bool is_key_in_array(uint8_t key, const uint8_t* arr, size_t count) {
    if (key == 0) return false;
    for (size_t i = 0; i < count; i++) {
        if (arr[i] == key) return true;
    }
    return false;
}

void kbd64_process_report(uint32_t dev_id, const uint8_t* report, size_t len) {
    if (!report || len < 8) {
        s_stats.invalid_reports++;
        return;
    }

    s_stats.reports_received++;

    /* Check ErrorRollOver */
    if (report[2] == HID_KEY_ERR_OVF) {
        return;
    }

    uint8_t mods = report[0];
    const uint8_t* curr_keys = &report[2];

    /* Update modifiers */
    uint32_t input_mods = 0;
    if (mods & HID_MOD_LCTRL)  input_mods |= INPUT_MOD_LCTRL;
    if (mods & HID_MOD_LSHIFT) input_mods |= INPUT_MOD_LSHIFT;
    if (mods & HID_MOD_LALT)   input_mods |= INPUT_MOD_LALT;
    if (mods & HID_MOD_LGUI)   input_mods |= INPUT_MOD_LGUI;
    if (mods & HID_MOD_RCTRL)  input_mods |= INPUT_MOD_RCTRL;
    if (mods & HID_MOD_RSHIFT) input_mods |= INPUT_MOD_RSHIFT;
    if (mods & HID_MOD_RALT)   input_mods |= INPUT_MOD_RALT;
    if (mods & HID_MOD_RGUI)   input_mods |= INPUT_MOD_RGUI;

    bool shift = (mods & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) != 0;

    /* Check Caps Lock toggle on press */
    for (int i = 0; i < 6; i++) {
        uint8_t key = curr_keys[i];
        if (key == HID_KEY_CAPSLOCK && !is_key_in_array(key, s_prev_keys, 6)) {
            s_stats.caps_lock = !s_stats.caps_lock;
        }
    }

    if (s_stats.caps_lock) {
        input_mods |= INPUT_MOD_CAPSLOCK;
    }
    s_stats.active_modifiers = input_mods;

    /* Detect Released Keys */
    for (int i = 0; i < 6; i++) {
        uint8_t old_key = s_prev_keys[i];
        if (old_key != 0 && !is_key_in_array(old_key, curr_keys, 6)) {
            char ascii = kbd64_translate_scancode(old_key, shift, s_stats.caps_lock);
            input64_push_key(dev_id, false, old_key, ascii, input_mods);
            s_stats.key_release_events++;
        }
    }

    /* Detect Pressed Keys */
    for (int i = 0; i < 6; i++) {
        uint8_t new_key = curr_keys[i];
        if (new_key != 0 && !is_key_in_array(new_key, s_prev_keys, 6)) {
            char ascii = kbd64_translate_scancode(new_key, shift, s_stats.caps_lock);
            input64_push_key(dev_id, true, new_key, ascii, input_mods);
            s_stats.key_press_events++;
        }
    }

    /* Save state */
    memcpy(s_prev_keys, curr_keys, 6);
    s_prev_mods = mods;
}

const kbd64_stats_t* kbd64_get_stats(void) {
    return &s_stats;
}

void kbd64_test(void) {
    serial64_print("[TEST-KBD64] Running USB HID Keyboard Verification Suite...\n");

    /* 1. Unshifted Translation */
    char c1 = kbd64_translate_scancode(HID_KEY_A, false, false);
    char c2 = kbd64_translate_scancode(HID_KEY_1, false, false);
    char c3 = kbd64_translate_scancode(HID_KEY_ENTER, false, false);
    if (c1 == 'a' && c2 == '1' && c3 == '\n') {
        serial64_print("[TEST-KBD64 1] PASS: Unshifted US keycode translation ('a', '1', '\\n')\n");
    } else {
        serial64_printf("[TEST-KBD64 1] FAIL: got '%c', '%c', %d\n", c1, c2, (int)c3);
    }

    /* 2. Shifted Translation */
    char s1 = kbd64_translate_scancode(HID_KEY_A, true, false);
    char s2 = kbd64_translate_scancode(HID_KEY_1, true, false);
    char s3 = kbd64_translate_scancode(HID_KEY_SLASH, true, false);
    if (s1 == 'A' && s2 == '!' && s3 == '?') {
        serial64_print("[TEST-KBD64 2] PASS: Shifted US keycode translation ('A', '!', '?')\n");
    } else {
        serial64_printf("[TEST-KBD64 2] FAIL: got '%c', '%c', '%c'\n", s1, s2, s3);
    }

    /* 3. Caps Lock Translation */
    char cl1 = kbd64_translate_scancode(HID_KEY_A, false, true);
    char cl2 = kbd64_translate_scancode(HID_KEY_A, true, true); /* Shift + CapsLock = lowercase */
    char cl3 = kbd64_translate_scancode(HID_KEY_1, false, true); /* Numbers unaffected by CapsLock */
    if (cl1 == 'A' && cl2 == 'a' && cl3 == '1') {
        serial64_print("[TEST-KBD64 3] PASS: Caps Lock translation (Uppercase letter, Shift toggle, numbers unchanged)\n");
    } else {
        serial64_printf("[TEST-KBD64 3] FAIL: got '%c', '%c', '%c'\n", cl1, cl2, cl3);
    }

    /* 4. Report Delta and Event Generation */
    uint32_t before_press = s_stats.key_press_events;
    uint32_t before_rel   = s_stats.key_release_events;

    /* Simulate Pressing 'B' (usage 0x05) */
    uint8_t rep1[8] = {0, 0, HID_KEY_A + 1, 0, 0, 0, 0, 0};
    kbd64_process_report(1, rep1, sizeof(rep1));

    /* Simulate Releasing 'B' */
    uint8_t rep2[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    kbd64_process_report(1, rep2, sizeof(rep2));

    if (s_stats.key_press_events == before_press + 1 && s_stats.key_release_events == before_rel + 1) {
        serial64_print("[TEST-KBD64 4] PASS: Report delta processing generated 1 Press and 1 Release event\n");
    } else {
        serial64_printf("[TEST-KBD64 4] FAIL: Press %d, Rel %d\n", s_stats.key_press_events, s_stats.key_release_events);
    }

    /* 5. Malformed Report Rejection */
    uint32_t before_inv = s_stats.invalid_reports;
    kbd64_process_report(1, rep1, 4); /* Too short (<8) */
    if (s_stats.invalid_reports == before_inv + 1) {
        serial64_print("[TEST-KBD64 5] PASS: Short/truncated report safely rejected\n");
    } else {
        serial64_print("[TEST-KBD64 5] FAIL: Short report was not marked invalid\n");
    }
}
