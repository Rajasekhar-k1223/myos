#ifndef ELSEA_ARCH_X86_64_AHCI_COMMAND64_H
#define ELSEA_ARCH_X86_64_AHCI_COMMAND64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "ahci_port64.h"

#define ATA_CMD_READ_DMA_EXT 0x25
#define ATA_CMD_IDENTIFY     0xEC

/* Register - Host to Device FIS (20 bytes) */
typedef struct __attribute__((packed)) {
    uint8_t  fis_type;      /* 0x27 */
    uint8_t  pmport:4;      /* Port multiplier */
    uint8_t  rsv0:3;        /* Reserved */
    uint8_t  c:1;           /* 1: Command, 0: Control */
    uint8_t  command;       /* Command register */
    uint8_t  featurel;      /* Feature register low */

    uint8_t  lba0;          /* LBA 7:0 */
    uint8_t  lba1;          /* LBA 15:8 */
    uint8_t  lba2;          /* LBA 23:16 */
    uint8_t  device;        /* Device register (bit 6 = 1 for LBA mode) */

    uint8_t  lba3;          /* LBA 31:24 */
    uint8_t  lba4;          /* LBA 39:32 */
    uint8_t  lba5;          /* LBA 47:40 */
    uint8_t  featureh;      /* Feature register high */

    uint8_t  countl;        /* Sector count 7:0 */
    uint8_t  counth;        /* Sector count 15:8 */
    uint8_t  icc;           /* Isochronous command completion */
    uint8_t  control;       /* Control register */

    uint8_t  rsv1[4];       /* Reserved */
} fis_reg_h2d_t;

int ahci_cmd_exec_sync(ahci_port_t* port, uint32_t timeout_ms);
int ahci_cmd_read_dma_ext(ahci_port_t* port, uint64_t lba, uint32_t count, uint64_t phys_buf, size_t buf_bytes);
int ahci_cmd_identify(ahci_port_t* port, uint64_t phys_buf);

#endif /* ELSEA_ARCH_X86_64_AHCI_COMMAND64_H */

