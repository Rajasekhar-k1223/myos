#include "mouse64.h"
#include "../../../input/input64.h"
#include "../../serial64.h"
#include <string.h>

static mouse64_stats_t s_stats;
static uint8_t         s_prev_buttons = 0;

void mouse64_init(void) {
    memset(&s_stats, 0, sizeof(s_stats));
    s_prev_buttons = 0;
    serial64_print("[MOUSE64] USB HID Mouse driver initialized.\n");
}

void mouse64_device_connected(void) {
    s_stats.connected_devices++;
    serial64_printf("[MOUSE64] Mouse connected. Active count: %d\n", s_stats.connected_devices);
}

void mouse64_device_disconnected(void) {
    if (s_stats.connected_devices > 0) {
        s_stats.connected_devices--;
    }
    serial64_printf("[MOUSE64] Mouse disconnected. Active count: %d\n", s_stats.connected_devices);
}

void mouse64_process_report(uint32_t dev_id, const uint8_t* report, size_t len) {
    if (!report || len < 3) {
        s_stats.invalid_reports++;
        return;
    }

    s_stats.reports_received++;

    uint8_t btns = report[0] & 0x07; /* Buttons: 1=Left, 2=Right, 4=Middle */
    int8_t  dx   = (int8_t)report[1];
    int8_t  dy   = (int8_t)report[2];
    int8_t  wheel = (len >= 4) ? (int8_t)report[3] : 0;

    if (dx != 0 || dy != 0) {
        s_stats.movement_events++;
    }

    if (btns != s_prev_buttons) {
        s_stats.button_events++;
    }

    if (wheel != 0) {
        s_stats.wheel_events++;
    }

    s_prev_buttons = btns;

    input64_update_mouse_relative(dev_id, dx, dy, wheel, btns);
}

const mouse64_stats_t* mouse64_get_stats(void) {
    return &s_stats;
}

void mouse64_test(void) {
    serial64_print("[TEST-MOUSE64] Running USB HID Mouse Verification Suite...\n");

    uint32_t before_m   = s_stats.movement_events;
    uint32_t before_btn = s_stats.button_events;
    uint32_t before_w   = s_stats.wheel_events;

    /* 1. Relative Movement */
    uint8_t rep_move[4] = {0, 15, -10, 0}; /* dx=+15, dy=-10 */
    mouse64_process_report(1, rep_move, sizeof(rep_move));
    if (s_stats.movement_events == before_m + 1) {
        serial64_print("[TEST-MOUSE64 1] PASS: Relative displacement (+15, -10) processed\n");
    } else {
        serial64_printf("[TEST-MOUSE64 1] FAIL: movement events count %d\n", s_stats.movement_events);
    }

    /* 2. Button Press (Left Button) */
    uint8_t rep_btn[4] = {MOUSE_BTN_LEFT, 0, 0, 0};
    mouse64_process_report(1, rep_btn, sizeof(rep_btn));

    /* Button Release */
    uint8_t rep_rel[4] = {0, 0, 0, 0};
    mouse64_process_report(1, rep_rel, sizeof(rep_rel));

    if (s_stats.button_events == before_btn + 2) {
        serial64_print("[TEST-MOUSE64 2] PASS: Left button press & release events processed\n");
    } else {
        serial64_printf("[TEST-MOUSE64 2] FAIL: button events count %d\n", s_stats.button_events);
    }

    /* 3. Wheel Scrolling */
    uint8_t rep_wheel[4] = {0, 0, 0, 2}; /* wheel = +2 */
    mouse64_process_report(1, rep_wheel, sizeof(rep_wheel));
    if (s_stats.wheel_events == before_w + 1) {
        serial64_print("[TEST-MOUSE64 3] PASS: Vertical wheel scroll event (+2) processed\n");
    } else {
        serial64_printf("[TEST-MOUSE64 3] FAIL: wheel events count %d\n", s_stats.wheel_events);
    }

    /* 4. Truncated Report Rejection */
    uint32_t before_inv = s_stats.invalid_reports;
    mouse64_process_report(1, rep_move, 2); /* Too short (< 3 bytes) */
    if (s_stats.invalid_reports == before_inv + 1) {
        serial64_print("[TEST-MOUSE64 4] PASS: Truncated mouse report (<3 bytes) rejected\n");
    } else {
        serial64_print("[TEST-MOUSE64 4] FAIL: Truncated report was not rejected\n");
    }
}
