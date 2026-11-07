#include "ahci_command64.h"
#include "../serial64.h"
#include <string.h>

int ahci_cmd_exec_sync(ahci_port_t* port, uint32_t timeout_ms) {
    if (!port || !port->dma_ready || !port->regs) {
        return -1;
    }

    volatile ahci_port_reg_t* regs = port->regs;

    /* 1. Wait until device is neither BSY nor DRQ */
    for (uint32_t i = 0; i < 50000; i++) {
        if ((regs->tfd & (AHCI_PORT_TFD_BSY | AHCI_PORT_TFD_DRQ)) == 0) break;
        for (volatile int d = 0; d < 100; d++) asm volatile("pause");
    }

    if ((regs->tfd & (AHCI_PORT_TFD_BSY | AHCI_PORT_TFD_DRQ)) != 0) {
        serial64_printf("[AHCI64] Port %u device busy before command issue (TFD=0x%x)\n",
                        (uint64_t)port->port_num, (uint64_t)regs->tfd);
        return -2;
    }

    /* 2. Clear pending interrupt status */
    regs->is = 0xFFFFFFFF;

    /* 3. Issue Command in Slot 0 */
    regs->ci = 1;

    /* 4. Poll for completion */
    uint32_t max_polls = (timeout_ms == 0) ? 5000000 : (timeout_ms * 10000);
    for (uint32_t poll = 0; poll < max_polls; poll++) {
        if ((regs->ci & 1) == 0) {
            /* Completed */
            if (regs->is & (1 << 30)) { /* Task File Error Status */
                serial64_printf("[AHCI64] Command on Port %u failed with Task File Error (TFD=0x%x, IS=0x%x)\n",
                                (uint64_t)port->port_num, (uint64_t)regs->tfd, (uint64_t)regs->is);
                return -3;
            }
            if (regs->tfd & AHCI_PORT_TFD_ERR) {
                serial64_printf("[AHCI64] Command on Port %u failed with Device Error (TFD=0x%x)\n",
                                (uint64_t)port->port_num, (uint64_t)regs->tfd);
                return -4;
            }
            return 0;
        }

        for (volatile int d = 0; d < 100; d++) {
            asm volatile("pause");
        }
    }

    serial64_printf("[AHCI64] Timeout waiting for command completion on Port %u (CI=0x%x, TFD=0x%x)\n",
                    (uint64_t)port->port_num, (uint64_t)regs->ci, (uint64_t)regs->tfd);
    return -5;
}

int ahci_cmd_identify(ahci_port_t* port, uint64_t phys_buf) {
    if (!port || !port->dma_ready || phys_buf == 0) return -1;

    uint16_t prdtl = 0;
    int rc = ahci_dma_build_prdt(phys_buf, 512, port->dma.cmd_table0, AHCI_MAX_PRDT_ENTRIES, &prdtl);
    if (rc != 0) return rc;

    /* Setup Command Header 0 */
    ahci_cmd_header_t* hdr = &port->dma.cmd_headers[0];
    hdr->cfl = sizeof(fis_reg_h2d_t) / sizeof(uint32_t); /* 5 Dwords */
    hdr->w = 0; /* Read */
    hdr->prdtl = prdtl;
    hdr->prdbc = 0;

    /* Construct Command FIS */
    fis_reg_h2d_t* fis = (fis_reg_h2d_t*)port->dma.cmd_table0->cfis;
    memset(fis, 0, sizeof(*fis));
    fis->fis_type = 0x27; /* Register H2D */
    fis->c = 1;           /* Command */
    fis->command = ATA_CMD_IDENTIFY;
    fis->device = 0;

    return ahci_cmd_exec_sync(port, 2000);
}

int ahci_cmd_read_dma_ext(ahci_port_t* port, uint64_t lba, uint32_t count, uint64_t phys_buf, size_t buf_bytes) {
    if (!port || !port->dma_ready || count == 0 || phys_buf == 0 || buf_bytes == 0) {
        return -1;
    }

    uint16_t prdtl = 0;
    int rc = ahci_dma_build_prdt(phys_buf, buf_bytes, port->dma.cmd_table0, AHCI_MAX_PRDT_ENTRIES, &prdtl);
    if (rc != 0) return rc;

    /* Setup Command Header 0 */
    ahci_cmd_header_t* hdr = &port->dma.cmd_headers[0];
    hdr->cfl = sizeof(fis_reg_h2d_t) / sizeof(uint32_t);
    hdr->w = 0; /* Read */
    hdr->prdtl = prdtl;
    hdr->prdbc = 0;

    /* Construct Command FIS */
    fis_reg_h2d_t* fis = (fis_reg_h2d_t*)port->dma.cmd_table0->cfis;
    memset(fis, 0, sizeof(*fis));
    fis->fis_type = 0x27;
    fis->c = 1;
    fis->command = ATA_CMD_READ_DMA_EXT;
    fis->device = (1 << 6); /* LBA mode */

    fis->lba0 = (uint8_t)(lba & 0xFF);
    fis->lba1 = (uint8_t)((lba >> 8) & 0xFF);
    fis->lba2 = (uint8_t)((lba >> 16) & 0xFF);
    fis->lba3 = (uint8_t)((lba >> 24) & 0xFF);
    fis->lba4 = (uint8_t)((lba >> 32) & 0xFF);
    fis->lba5 = (uint8_t)((lba >> 40) & 0xFF);

    fis->countl = (uint8_t)(count & 0xFF);
    fis->counth = (uint8_t)((count >> 8) & 0xFF);

    return ahci_cmd_exec_sync(port, 5000);
}

