#ifndef ELSEA_ARCH_X86_64_AHCI_PORT64_H
#define ELSEA_ARCH_X86_64_AHCI_PORT64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "ahci_dma64.h"

/* SATA Port Signatures */
#define AHCI_SIG_ATA    0x00000101
#define AHCI_SIG_ATAPI  0xEB140101
#define AHCI_SIG_SEMB   0xC33C0101
#define AHCI_SIG_PM     0x96690101

/* Port Register Bits */
#define AHCI_PORT_CMD_ST    (1 << 0)
#define AHCI_PORT_CMD_SUD   (1 << 1)
#define AHCI_PORT_CMD_POD   (1 << 2)
#define AHCI_PORT_CMD_CLO   (1 << 3)
#define AHCI_PORT_CMD_FRE   (1 << 4)
#define AHCI_PORT_CMD_FR    (1 << 14)
#define AHCI_PORT_CMD_CR    (1 << 15)

#define AHCI_PORT_TFD_ERR   (1 << 0)
#define AHCI_PORT_TFD_DRQ   (1 << 3)
#define AHCI_PORT_TFD_BSY   (1 << 7)

#define AHCI_PORT_SSTS_DET_MASK     0x0F
#define AHCI_PORT_SSTS_DET_PRESENT  0x03
#define AHCI_PORT_SSTS_IPM_MASK     0x0F00
#define AHCI_PORT_SSTS_IPM_ACTIVE   0x0100

typedef enum {
    AHCI_DEV_TYPE_NONE    = 0,
    AHCI_DEV_TYPE_SATA    = 1,
    AHCI_DEV_TYPE_SATAPI  = 2,
    AHCI_DEV_TYPE_SEMB    = 3,
    AHCI_DEV_TYPE_PM      = 4,
    AHCI_DEV_TYPE_UNKNOWN = 5
} ahci_device_type_t;

/* 128-byte Port Register Window */
typedef struct __attribute__((packed)) {
    volatile uint32_t clb;      /* 0x00: Command List Base low */
    volatile uint32_t clbu;     /* 0x04: Command List Base high */
    volatile uint32_t fb;       /* 0x08: FIS Base low */
    volatile uint32_t fbu;      /* 0x0C: FIS Base high */
    volatile uint32_t is;       /* 0x10: Interrupt Status */
    volatile uint32_t ie;       /* 0x14: Interrupt Enable */
    volatile uint32_t cmd;      /* 0x18: Command and Status */
    volatile uint32_t rsv0;     /* 0x1C: Reserved */
    volatile uint32_t tfd;      /* 0x20: Task File Data */
    volatile uint32_t sig;      /* 0x24: Signature */
    volatile uint32_t ssts;     /* 0x28: SATA Status (SCR0) */
    volatile uint32_t sctl;     /* 0x2C: SATA Control (SCR2) */
    volatile uint32_t serr;     /* 0x30: SATA Error (SCR1) */
    volatile uint32_t sact;     /* 0x34: SATA Active (SCR3) */
    volatile uint32_t ci;       /* 0x38: Command Issue */
    volatile uint32_t sntf;     /* 0x3C: SNotification */
    volatile uint32_t fbs;      /* 0x40: FIS-based Switching */
    volatile uint32_t devslp;   /* 0x44: Device Sleep */
    volatile uint32_t rsv1[10]; /* 0x48-0x6F: Reserved */
    volatile uint32_t vendor[4];/* 0x70-0x7F: Vendor Specific */
} ahci_port_reg_t;

typedef struct {
    uint8_t             port_num;
    bool                implemented;
    bool                connected;
    ahci_device_type_t  type;
    uint32_t            link_speed; /* 1=1.5Gbps, 2=3.0Gbps, 3=6.0Gbps */
    volatile ahci_port_reg_t* regs;
    ahci_port_dma_t     dma;
    bool                dma_ready;
} ahci_port_t;

int  ahci_port_stop(volatile ahci_port_reg_t* regs);
int  ahci_port_start(volatile ahci_port_reg_t* regs);
ahci_device_type_t ahci_port_probe_type(volatile ahci_port_reg_t* regs);
int  ahci_port_init(ahci_port_t* port, uint8_t port_num, volatile ahci_port_reg_t* regs);
void ahci_port_deinit(ahci_port_t* port);

#endif /* ELSEA_ARCH_X86_64_AHCI_PORT64_H */

