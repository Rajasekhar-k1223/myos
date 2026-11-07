#include "ahci_port64.h"
#include "../serial64.h"
#include <string.h>

int ahci_port_stop(volatile ahci_port_reg_t* regs) {
    if (!regs) return -1;

    /* 1. Clear ST (bit 0) */
    regs->cmd &= ~AHCI_PORT_CMD_ST;

    /* Wait for CR (bit 15) to clear */
    for (uint32_t i = 0; i < 50000; i++) {
        if ((regs->cmd & AHCI_PORT_CMD_CR) == 0) break;
        for (volatile int d = 0; d < 100; d++) asm volatile("pause");
    }

    /* 2. Clear FRE (bit 4) */
    regs->cmd &= ~AHCI_PORT_CMD_FRE;

    /* Wait for FR (bit 14) to clear */
    for (uint32_t i = 0; i < 50000; i++) {
        if ((regs->cmd & AHCI_PORT_CMD_FR) == 0) break;
        for (volatile int d = 0; d < 100; d++) asm volatile("pause");
    }

    return 0;
}

int ahci_port_start(volatile ahci_port_reg_t* regs) {
    if (!regs) return -1;

    /* Wait until CR clears */
    for (uint32_t i = 0; i < 50000; i++) {
        if ((regs->cmd & AHCI_PORT_CMD_CR) == 0) break;
        for (volatile int d = 0; d < 100; d++) asm volatile("pause");
    }

    /* Set FRE then ST */
    regs->cmd |= AHCI_PORT_CMD_FRE;
    regs->cmd |= AHCI_PORT_CMD_ST;

    return 0;
}

ahci_device_type_t ahci_port_probe_type(volatile ahci_port_reg_t* regs) {
    if (!regs) return AHCI_DEV_TYPE_NONE;

    uint32_t ssts = regs->ssts;
    uint8_t ipm = (ssts >> 8) & 0x0F;
    uint8_t det = ssts & 0x0F;

    if (det != AHCI_PORT_SSTS_DET_PRESENT || ipm != 0x01) {
        return AHCI_DEV_TYPE_NONE;
    }

    uint32_t sig = regs->sig;
    switch (sig) {
        case AHCI_SIG_ATAPI: return AHCI_DEV_TYPE_SATAPI;
        case AHCI_SIG_SEMB:  return AHCI_DEV_TYPE_SEMB;
        case AHCI_SIG_PM:    return AHCI_DEV_TYPE_PM;
        case AHCI_SIG_ATA:   return AHCI_DEV_TYPE_SATA;
        default:             return AHCI_DEV_TYPE_SATA; /* Default to standard SATA */
    }
}

int ahci_port_init(ahci_port_t* port, uint8_t port_num, volatile ahci_port_reg_t* regs) {
    if (!port || !regs) return -1;
    memset(port, 0, sizeof(*port));

    port->port_num = port_num;
    port->regs = regs;
    port->implemented = true;

    /* Stop port engine before updating registers */
    ahci_port_stop(regs);

    /* Determine connection state and device type */
    port->type = ahci_port_probe_type(regs);
    port->connected = (port->type != AHCI_DEV_TYPE_NONE);

    uint32_t ssts = regs->ssts;
    port->link_speed = (ssts >> 4) & 0x0F;

    if (!port->connected) {
        return 0; /* No device on port; remaining unconfigured */
    }

    /* Allocate port DMA structures */
    int rc = ahci_port_dma_alloc(&port->dma);
    if (rc != 0) {
        serial64_printf("[AHCI64] Port %u DMA allocation failed: rc=%d\n", (uint64_t)port_num, (uint64_t)rc);
        return rc;
    }

    /* Program Base Addresses */
    regs->clb  = (uint32_t)(port->dma.cmd_headers_phys & 0xFFFFFFFF);
    regs->clbu = (uint32_t)(port->dma.cmd_headers_phys >> 32);
    regs->fb   = (uint32_t)(port->dma.rx_fis_phys & 0xFFFFFFFF);
    regs->fbu  = (uint32_t)(port->dma.rx_fis_phys >> 32);

    /* Clear errors and interrupts */
    regs->serr = 0xFFFFFFFF;
    regs->is   = 0xFFFFFFFF;

    /* Start port engine */
    ahci_port_start(regs);
    port->dma_ready = true;

    serial64_printf("[AHCI64] Port %u initialized (Type: %s, Speed: Gen %u, CLB: 0x%x, FB: 0x%x)\n",
                    (uint64_t)port_num,
                    (port->type == AHCI_DEV_TYPE_SATA) ? "SATA HDD/SSD" : "ATAPI/Other",
                    (uint64_t)port->link_speed,
                    port->dma.cmd_headers_phys, port->dma.rx_fis_phys);
    return 0;
}

void ahci_port_deinit(ahci_port_t* port) {
    if (!port || !port->regs) return;
    ahci_port_stop(port->regs);
    if (port->dma_ready) {
        ahci_port_dma_free(&port->dma);
        port->dma_ready = false;
    }
}

