#ifndef ELSEA_X86_64_MOUSE64_H
#define ELSEA_X86_64_MOUSE64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define MOUSE_BTN_LEFT    (1 << 0)
#define MOUSE_BTN_RIGHT   (1 << 1)
#define MOUSE_BTN_MIDDLE  (1 << 2)
#define MOUSE_BTN_SIDE    (1 << 3)
#define MOUSE_BTN_EXTRA   (1 << 4)

typedef struct {
    uint32_t connected_devices;
    uint32_t reports_received;
    uint32_t movement_events;
    uint32_t button_events;
    uint32_t wheel_events;
    uint32_t invalid_reports;
} mouse64_stats_t;

void mouse64_init(void);
void mouse64_device_connected(void);
void mouse64_device_disconnected(void);
void mouse64_process_report(uint32_t dev_id, const uint8_t* report, size_t len);
const mouse64_stats_t* mouse64_get_stats(void);
void mouse64_test(void);

#endif /* ELSEA_X86_64_MOUSE64_H */

