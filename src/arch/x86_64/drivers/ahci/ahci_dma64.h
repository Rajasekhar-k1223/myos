#ifndef ELSEA_ARCH_X86_64_AHCI_DMA64_H
#define ELSEA_ARCH_X86_64_AHCI_DMA64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../../memory/dma64.h"

#define AHCI_MAX_PRDT_ENTRIES 16
#define AHCI_MAX_BYTES_PER_PRD (4 * 1024 * 1024) /* 4 MiB */

/* 32-byte Command Header */
typedef struct __attribute__((packed)) {
    uint8_t  cfl:5;     /* Command FIS length in Dwords (e.g. 5) */
    uint8_t  a:1;       /* ATAPI */
    uint8_t  w:1;       /* Write (0=Read, 1=Write) */
    uint8_t  p:1;       /* Prefetchable */
    uint8_t  r:1;       /* Reset */
    uint8_t  b:1;       /* BIST */
    uint8_t  c:1;       /* Clear Busy upon R_OK */
    uint8_t  rsv0:1;    /* Reserved */
    uint8_t  pmp:4;     /* Port Multiplier Port */
    uint16_t prdtl;     /* PRDT Length in entries */
    volatile uint32_t prdbc; /* PRD Byte Count transferred */
    uint32_t ctba;      /* Command Table Base Address low 32 bits (128B aligned) */
    uint32_t ctbau;     /* Command Table Base Address high 32 bits */
    uint32_t rsv1[4];   /* Reserved */
} ahci_cmd_header_t;

/* 16-byte PRDT Entry */
typedef struct __attribute__((packed)) {
    uint32_t dba;       /* Data Base Address low 32 bits (2B aligned) */
    uint32_t dbau;      /* Data Base Address high 32 bits */
    uint32_t rsv0;      /* Reserved */
    uint32_t dbc:22;    /* Byte count (0-based: byte_count - 1) */
    uint32_t rsv1:9;    /* Reserved */
    uint32_t i:1;       /* Interrupt on completion */
} ahci_prdt_entry_t;

/* Command Table */
typedef struct __attribute__((packed)) {
    uint8_t  cfis[64];  /* Command FIS */
    uint8_t  acmd[16];  /* ATAPI Command */
    uint8_t  rsv[48];   /* Reserved */
    ahci_prdt_entry_t prdt[AHCI_MAX_PRDT_ENTRIES];
} ahci_cmd_table_t;

/* 256-byte Received FIS Area */
typedef struct __attribute__((packed)) {
    uint8_t  dsfis[28]; /* DMA Setup FIS */
    uint8_t  rsv0[4];
    uint8_t  psfis[20]; /* PIO Setup FIS */
    uint8_t  rsv1[12];
    uint8_t  rfis[20];  /* D2H Register FIS */
    uint8_t  rsv2[4];
    uint8_t  sdbfis[8]; /* Set Device Bits FIS */
    uint8_t  ufis[64];  /* Unknown FIS */
    uint8_t  rsv3[96];  /* Reserved */
} ahci_received_fis_t;

/* Per-Port DMA Context (All backed by a single 4096-byte DMA frame) */
typedef struct {
    dma_buffer_t         dma_frame;
    ahci_cmd_header_t*   cmd_headers;  /* 32 entries (1024 bytes) at offset 0 */
    uint64_t             cmd_headers_phys;
    ahci_received_fis_t* rx_fis;       /* 256 bytes at offset 1024 */
    uint64_t             rx_fis_phys;
    ahci_cmd_table_t*    cmd_table0;   /* Command table 0 at offset 1280 */
    uint64_t             cmd_table0_phys;
} ahci_port_dma_t;

int  ahci_port_dma_alloc(ahci_port_dma_t* port_dma);
void ahci_port_dma_free(ahci_port_dma_t* port_dma);
int  ahci_dma_build_prdt(uint64_t phys_addr, size_t length, ahci_cmd_table_t* cmd_tbl,
                         uint16_t max_prdt, uint16_t* out_prdtl);
void ahci_dma_test(void);

#endif /* ELSEA_ARCH_X86_64_AHCI_DMA64_H */

