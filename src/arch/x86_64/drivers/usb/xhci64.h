#ifndef ELSEA_X86_64_XHCI64_H
#define ELSEA_X86_64_XHCI64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "../../memory/dma64.h"

#define XHCI_MAX_PORTS    32
#define XHCI_MAX_SLOTS    32
#define XHCI_MAX_DEVICES  16
#define XHCI_RING_TRB_COUNT 64

/* Capability Registers */
#define XHCI_CAP_CAPLENGTH     0x00
#define XHCI_CAP_HCIVERSION    0x02
#define XHCI_CAP_HCSPARAMS1    0x04
#define XHCI_CAP_HCSPARAMS2    0x08
#define XHCI_CAP_HCSPARAMS3    0x0C
#define XHCI_CAP_HCCPARAMS1    0x10
#define XHCI_CAP_DBOFF         0x14
#define XHCI_CAP_RTSOFF        0x18
#define XHCI_CAP_HCCPARAMS2    0x1C

/* Operational Registers (offset from op_base) */
#define XHCI_OP_USBCMD         0x00
#define XHCI_OP_USBSTS         0x04
#define XHCI_OP_PAGESIZE       0x08
#define XHCI_OP_DNCTRL         0x14
#define XHCI_OP_CRCR           0x18
#define XHCI_OP_DCBAAP         0x30
#define XHCI_OP_CONFIG         0x38
#define XHCI_OP_PORTSC_BASE    0x400

/* USBCMD bits */
#define XHCI_CMD_RS            (1 << 0)
#define XHCI_CMD_HCRST         (1 << 1)
#define XHCI_CMD_INTE          (1 << 2)
#define XHCI_CMD_HSEE          (1 << 3)

/* USBSTS bits */
#define XHCI_STS_HCH           (1 << 0)
#define XHCI_STS_HSE           (1 << 2)
#define XHCI_STS_EINT          (1 << 3)
#define XHCI_STS_PCD           (1 << 4)
#define XHCI_STS_CNR           (1 << 11)

/* PORTSC bits */
#define XHCI_PORTSC_CCS        (1 << 0)
#define XHCI_PORTSC_PED        (1 << 1)
#define XHCI_PORTSC_OCA        (1 << 2)
#define XHCI_PORTSC_PR         (1 << 4)
#define XHCI_PORTSC_PP         (1 << 9)
#define XHCI_PORTSC_SPEED_SHIFT 10
#define XHCI_PORTSC_SPEED_MASK  (0xF << 10)
#define XHCI_PORTSC_CSC        (1 << 17)
#define XHCI_PORTSC_PEC        (1 << 18)
#define XHCI_PORTSC_WRC        (1 << 19)
#define XHCI_PORTSC_OCC        (1 << 20)
#define XHCI_PORTSC_PRC        (1 << 21)
#define XHCI_PORTSC_PLC        (1 << 22)
#define XHCI_PORTSC_CEC        (1 << 23)

/* Runtime Registers (offset from rt_base) */
#define XHCI_RT_IMAN           0x20
#define XHCI_RT_IMOD           0x24
#define XHCI_RT_ERSTSZ         0x28
#define XHCI_RT_ERSTBA         0x30
#define XHCI_RT_ERDP           0x38

/* TRB Types */
#define TRB_TYPE_NORMAL        1
#define TRB_TYPE_SETUP_STAGE   2
#define TRB_TYPE_DATA_STAGE    3
#define TRB_TYPE_STATUS_STAGE  4
#define TRB_TYPE_LINK          6
#define TRB_TYPE_EVENT_DATA    7
#define TRB_TYPE_NOOP_CMD      8
#define TRB_TYPE_ENABLE_SLOT   9
#define TRB_TYPE_DISABLE_SLOT  10
#define TRB_TYPE_ADDRESS_DEV   11
#define TRB_TYPE_CONFIG_EP     12
#define TRB_TYPE_EVAL_CTX      13
#define TRB_TYPE_RESET_EP      14
#define TRB_TYPE_XFER_EVENT    32
#define TRB_TYPE_CMD_COMPLETION 33
#define TRB_TYPE_PORT_CHANGE   34

/* TRB Structure (16 bytes) */
typedef struct {
    uint64_t parameter;
    uint32_t status;
    uint32_t control;
} __attribute__((packed)) xhci_trb_t;

/* Event Ring Segment Table Entry (16 bytes) */
typedef struct {
    uint64_t ring_segment_base_address;
    uint16_t ring_segment_size;
    uint16_t reserved1;
    uint32_t reserved2;
} __attribute__((packed)) xhci_erst_entry_t;

/* Standard USB Descriptors */
typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t bcdUSB;
    uint8_t  bDeviceClass;
    uint8_t  bDeviceSubClass;
    uint8_t  bDeviceProtocol;
    uint8_t  bMaxPacketSize0;
    uint16_t idVendor;
    uint16_t idProduct;
    uint16_t bcdDevice;
    uint8_t  iManufacturer;
    uint8_t  iProduct;
    uint8_t  iSerialNumber;
    uint8_t  bNumConfigurations;
} __attribute__((packed)) usb_device_descriptor_t;

typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t wTotalLength;
    uint8_t  bNumInterfaces;
    uint8_t  bConfigurationValue;
    uint8_t  iConfiguration;
    uint8_t  bmAttributes;
    uint8_t  bMaxPower;
} __attribute__((packed)) usb_config_descriptor_t;

typedef struct {
    uint8_t bLength;
    uint8_t bDescriptorType;
    uint8_t bInterfaceNumber;
    uint8_t bAlternateSetting;
    uint8_t bNumEndpoints;
    uint8_t bInterfaceClass;
    uint8_t bInterfaceSubClass;
    uint8_t bInterfaceProtocol;
    uint8_t iInterface;
} __attribute__((packed)) usb_interface_descriptor_t;

typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint8_t  bEndpointAddress;
    uint8_t  bmAttributes;
    uint16_t wMaxPacketSize;
    uint8_t  bInterval;
} __attribute__((packed)) usb_endpoint_descriptor_t;

typedef struct {
    bool     connected;
    bool     enabled;
    bool     is_usb3;
    uint8_t  speed; /* 1=Full, 2=Low, 3=High, 4=Super */
    uint32_t port_num;
} xhci_port_info_t;

typedef struct {
    uint8_t  slot_id;
    uint8_t  port_num;
    uint8_t  speed;
    uint16_t vendor_id;
    uint16_t product_id;
    uint8_t  device_class;
    uint8_t  subclass;
    uint8_t  protocol;
    uint8_t  max_packet_size;
    bool     enumerated;
} xhci_device_info_t;

typedef struct {
    bool     present;
    bool     running;
    uint16_t pci_vendor;
    uint16_t pci_device;
    uint16_t hci_version;
    uint8_t  max_slots;
    uint8_t  max_ports;
    bool     has_64bit_dma;
    const char* dma_backend; /* "IDENTITY" */
    uint32_t total_ports;
    uint32_t connected_ports;
    uint32_t usb2_ports;
    uint32_t usb3_ports;
    uint32_t devices_detected;
    uint32_t devices_enumerated;
    uint32_t failed_devices;
    uint32_t commands_completed;
    uint32_t port_events;
    uint32_t transfer_events;
    uint32_t timeout_count;
    const char* event_mode; /* "POLLING" */
    xhci_port_info_t   ports[XHCI_MAX_PORTS];
    xhci_device_info_t devices[XHCI_MAX_DEVICES];
} xhci_status_t;

int  xhci64_init(void);
bool xhci64_is_active(void);
const xhci_status_t* xhci64_get_status(void);
void xhci64_print_diagnostics(void);
void xhci64_test(void);

int  xhci64_control_transfer(uint8_t slot_id, uint8_t req_type, uint8_t request, uint16_t value, uint16_t index, uint16_t length, void* buffer, bool in_dir);
int  xhci64_configure_endpoint(uint8_t slot_id, uint8_t ep_addr, uint8_t ep_type, uint16_t max_packet_size, uint8_t interval, dma_buffer_t* ring_buf);
int  xhci64_submit_transfer(uint8_t slot_id, uint8_t dci, dma_buffer_t* ring_buf, uint32_t* ring_idx, uint8_t* cycle_state, dma_buffer_t* data_buf, uint16_t length);
bool xhci64_check_event(xhci_trb_t* out_evt);

#endif /* ELSEA_X86_64_XHCI64_H */

