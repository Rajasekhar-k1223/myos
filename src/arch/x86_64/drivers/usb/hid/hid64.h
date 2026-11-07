#ifndef ELSEA_X86_64_HID64_H
#define ELSEA_X86_64_HID64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "keyboard64.h"
#include "mouse64.h"
#include "hid_parser.h"
#include "../xhci64.h"

#define HID_MAX_DEVICES 8

typedef enum {
    HID_DEV_NONE = 0,
    HID_DEV_KEYBOARD,
    HID_DEV_MOUSE,
    HID_DEV_GENERIC
} hid_device_type_t;

typedef struct {
    uint8_t            slot_id;
    uint8_t            port_num;
    uint8_t            iface_num;
    uint8_t            ep_addr;
    uint8_t            dci;
    uint16_t           max_packet_size;
    uint8_t            interval;
    hid_device_type_t  type;
    bool               active;
    int                input_dev_id;

    /* DMA resources */
    dma_buffer_t       ep_ring_buf;
    dma_buffer_t       report_buf;
    uint32_t           ring_idx;
    uint8_t            ring_cycle;

    /* Report Descriptor info */
    hid_report_info_t  report_info;

    /* Device metrics */
    uint32_t           reports_received;
    uint32_t           transfer_errors;
} hid_device_t;

typedef struct {
    uint32_t total_devices;
    uint32_t keyboards;
    uint32_t mice;
    uint32_t unsupported_hid;
} hid_inventory_t;

void hid64_init(void);
int  hid64_attach_device(uint8_t slot_id, uint8_t port_num);
void hid64_detach_device(uint8_t slot_id);
void hid64_poll(void);
const hid_inventory_t* hid64_get_inventory(void);
void hid64_print_diagnostics(void);
void hid64_test(void);

#endif /* ELSEA_X86_64_HID64_H */

