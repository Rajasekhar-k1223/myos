#ifndef ELSEA_X86_64_E1000_64_H
#define ELSEA_X86_64_E1000_64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../../net/net_device.h"
#include "../../net/net_buf.h"

/* PCI Identification */
#define E1000_VENDOR_INTEL 0x8086
#define E1000_DEV_82540EM  0x100E

/* Core MMIO Register Offsets */
#define E1000_REG_CTRL      0x0000 /* Device Control */
#define E1000_REG_STATUS    0x0008 /* Device Status */
#define E1000_REG_EECD      0x0010 /* EEPROM Control */
#define E1000_REG_EERD      0x0014 /* EEPROM Read */
#define E1000_REG_CTRL_EXT  0x0018 /* Extended Device Control */
#define E1000_REG_ICR       0x00C0 /* Interrupt Cause Read */
#define E1000_REG_ICS       0x00C8 /* Interrupt Cause Set */
#define E1000_REG_IMS       0x00D0 /* Interrupt Mask Set / Read */
#define E1000_REG_IMC       0x00D8 /* Interrupt Mask Clear */
#define E1000_REG_RCTL      0x0100 /* Receive Control */
#define E1000_REG_TCTL      0x0400 /* Transmit Control */
#define E1000_REG_TIPG      0x0410 /* Transmit Inter-Packet Gap */
#define E1000_REG_RDBAL     0x2800 /* RX Descriptor Base Low */
#define E1000_REG_RDBAH     0x2804 /* RX Descriptor Base High */
#define E1000_REG_RDLEN     0x2808 /* RX Descriptor Length */
#define E1000_REG_RDH       0x2810 /* RX Descriptor Head */
#define E1000_REG_RDT       0x2818 /* RX Descriptor Tail */
#define E1000_REG_TDBAL     0x3800 /* TX Descriptor Base Low */
#define E1000_REG_TDBAH     0x3804 /* TX Descriptor Base High */
#define E1000_REG_TDLEN     0x3808 /* TX Descriptor Length */
#define E1000_REG_TDH       0x3810 /* TX Descriptor Head */
#define E1000_REG_TDT       0x3818 /* TX Descriptor Tail */
#define E1000_REG_MTA       0x5200 /* Multicast Table Array (128 regs) */
#define E1000_REG_RAL       0x5400 /* Receive Address Low */
#define E1000_REG_RAH       0x5404 /* Receive Address High */

/* Control Register (CTRL) Bits */
#define E1000_CTRL_FD       (1U << 0)  /* Full Duplex */
#define E1000_CTRL_ASDE     (1U << 5)  /* Auto-Speed Detection Enable */
#define E1000_CTRL_SLU      (1U << 6)  /* Set Link Up */
#define E1000_CTRL_RST      (1U << 26) /* Device Reset */

/* Status Register (STATUS) Bits */
#define E1000_STATUS_FD     (1U << 0)  /* Full Duplex */
#define E1000_STATUS_LU     (1U << 1)  /* Link Up */
#define E1000_STATUS_SPEED_MASK (3U << 6)
#define E1000_STATUS_SPEED_10   (0U << 6)
#define E1000_STATUS_SPEED_100  (1U << 6)
#define E1000_STATUS_SPEED_1000 (2U << 6)

/* Receive Control Register (RCTL) Bits */
#define E1000_RCTL_EN       (1U << 1)  /* Receiver Enable */
#define E1000_RCTL_SBP      (1U << 2)  /* Store Bad Packets */
#define E1000_RCTL_UPE      (1U << 3)  /* Unicast Promiscuous Enable */
#define E1000_RCTL_MPE      (1U << 4)  /* Multicast Promiscuous Enable */
#define E1000_RCTL_LPE      (1U << 5)  /* Long Packet Enable */
#define E1000_RCTL_BAM      (1U << 15) /* Broadcast Accept Mode */
#define E1000_RCTL_BSIZE_2048 (0U << 16) /* Buffer Size 2048 Bytes */
#define E1000_RCTL_SECRC    (1U << 26) /* Strip Ethernet CRC */

/* Transmit Control Register (TCTL) Bits */
#define E1000_TCTL_EN       (1U << 1)  /* Transmitter Enable */
#define E1000_TCTL_PSP      (1U << 3)  /* Pad Short Packets */
#define E1000_TCTL_CT_SHIFT 4          /* Collision Threshold */
#define E1000_TCTL_COLD_SHIFT 12       /* Collision Distance */

/* Interrupt Bits (ICR / IMS / IMC) */
#define E1000_ICR_TXDW      (1U << 0)  /* Transmit Descriptor Written Back */
#define E1000_ICR_TXQE      (1U << 1)  /* Transmit Queue Empty */
#define E1000_ICR_LSC       (1U << 2)  /* Link Status Change */
#define E1000_ICR_RXSEQ     (1U << 3)  /* Receive Sequence Error */
#define E1000_ICR_RXDMT0    (1U << 4)  /* Receive Descriptor Minimum Threshold Reached */
#define E1000_ICR_RXT0      (1U << 7)  /* Receive Timer Interrupt */

/* Receive Descriptor (Legacy format: 16 bytes) */
typedef struct {
    uint64_t buffer_addr;
    volatile uint16_t length;
    volatile uint16_t checksum;
    volatile uint8_t  status;
    volatile uint8_t  errors;
    volatile uint16_t special;
} __attribute__((packed)) e1000_rx_desc_t;

#define E1000_RXD_STAT_DD   (1U << 0)  /* Descriptor Done */
#define E1000_RXD_STAT_EOP  (1U << 1)  /* End of Packet */
#define E1000_RXD_STAT_IXSM (1U << 2)  /* Ignore Checksum */
#define E1000_RXD_ERR_CE    (1U << 0)  /* CRC Error */
#define E1000_RXD_ERR_SE    (1U << 1)  /* Symbol Error */
#define E1000_RXD_ERR_SEQ   (1U << 2)  /* Sequence Error */
#define E1000_RXD_ERR_RXE   (1U << 7)  /* RX Data Error */

/* Transmit Descriptor (Legacy format: 16 bytes) */
typedef struct {
    uint64_t buffer_addr;
    uint16_t length;
    uint8_t  cso;
    uint8_t  cmd;
    volatile uint8_t  status;
    uint8_t  css;
    uint16_t special;
} __attribute__((packed)) e1000_tx_desc_t;

#define E1000_TXD_CMD_EOP   (1U << 0)  /* End of Packet */
#define E1000_TXD_CMD_IFCS  (1U << 1)  /* Insert FCS/CRC */
#define E1000_TXD_CMD_IC    (1U << 2)  /* Insert Checksum */
#define E1000_TXD_CMD_RS    (1U << 3)  /* Report Status */
#define E1000_TXD_STAT_DD   (1U << 0)  /* Descriptor Done */

#define E1000_NUM_RX_DESC   32
#define E1000_NUM_TX_DESC   32

typedef struct {
    bool         present;
    bool         initialized;
    uint16_t     vendor_id;
    uint16_t     device_id;
    uint8_t      mac[6];
    bool         link_up;
    uint32_t     link_speed_mbps;
    bool         full_duplex;

    uint64_t     mmio_phys;
    uint64_t     mmio_virt;
    uint64_t     mmio_size;

    uint8_t      irq_line;
    uint8_t      interrupt_vector;

    /* Descriptors & Buffers */
    e1000_rx_desc_t* rx_ring;
    uint64_t         rx_ring_phys;
    net_buf_t*       rx_buffers[E1000_NUM_RX_DESC];
    uint32_t         rx_curr;

    e1000_tx_desc_t* tx_ring;
    uint64_t         tx_ring_phys;
    net_buf_t*       tx_buffers[E1000_NUM_TX_DESC];
    uint32_t         tx_tail;

    net_device_t     net_dev;
} e1000_device_t;

int                  e1000_init(void);
const e1000_device_t* e1000_get_device(void);
int                  e1000_transmit(net_device_t* dev, const void* frame, size_t len);
int                  e1000_poll_rx(net_device_t* dev);
int                  e1000_quiesce(void);
void                 e1000_irq_handler(void);
void                 e1000_print_diagnostics(void);
void                 e1000_test(void);

#endif /* ELSEA_X86_64_E1000_64_H */

