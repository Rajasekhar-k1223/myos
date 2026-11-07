#include "ahci_dma64.h"
#include "../serial64.h"
#include <string.h>

int ahci_port_dma_alloc(ahci_port_dma_t* port_dma) {
    if (!port_dma) return -1;
    memset(port_dma, 0, sizeof(*port_dma));

    /* Allocate 1 page (4096 bytes, 4096 alignment) zeroed */
    int rc = dma64_alloc(4096, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &port_dma->dma_frame);
    if (rc != 0 || port_dma->dma_frame.virtual_address == NULL) {
        serial64_printf("[AHCI64] Failed to allocate port DMA frame: rc=%d\n", (uint64_t)rc);
        return rc;
    }

    uint8_t* vbase = (uint8_t*)port_dma->dma_frame.virtual_address;
    uint64_t pbase = port_dma->dma_frame.physical_address;

    /* Command list: offset 0 (1024 bytes, 1024-byte aligned) */
    port_dma->cmd_headers = (ahci_cmd_header_t*)(vbase + 0);
    port_dma->cmd_headers_phys = pbase + 0;

    /* Received FIS: offset 1024 (256 bytes, 256-byte aligned) */
    port_dma->rx_fis = (ahci_received_fis_t*)(vbase + 1024);
    port_dma->rx_fis_phys = pbase + 1024;

    /* Command Table 0: offset 1280 (128-byte aligned) */
    port_dma->cmd_table0 = (ahci_cmd_table_t*)(vbase + 1280);
    port_dma->cmd_table0_phys = pbase + 1280;

    /* Link Command Header 0 to Command Table 0 */
    port_dma->cmd_headers[0].ctba  = (uint32_t)(port_dma->cmd_table0_phys & 0xFFFFFFFF);
    port_dma->cmd_headers[0].ctbau = (uint32_t)(port_dma->cmd_table0_phys >> 32);

    return 0;
}

void ahci_port_dma_free(ahci_port_dma_t* port_dma) {
    if (!port_dma) return;
    if (port_dma->dma_frame.virtual_address) {
        dma64_free(&port_dma->dma_frame);
    }
    memset(port_dma, 0, sizeof(*port_dma));
}

int ahci_dma_build_prdt(uint64_t phys_addr, size_t length, ahci_cmd_table_t* cmd_tbl,
                         uint16_t max_prdt, uint16_t* out_prdtl) {
    if (!cmd_tbl || length == 0 || max_prdt == 0 || !out_prdtl) {
        return -1;
    }

    /* Buffer must be 2-byte aligned per AHCI spec */
    if ((phys_addr & 1) != 0) {
        serial64_print("[AHCI64] PRDT build error: unaligned buffer physical address\n");
        return -2;
    }

    uint64_t cur_phys = phys_addr;
    size_t remaining = length;
    uint16_t entry_count = 0;

    while (remaining > 0) {
        if (entry_count >= max_prdt) {
            serial64_printf("[AHCI64] PRDT build error: length %u exceeds max entries %u\n",
                            (uint64_t)length, (uint64_t)max_prdt);
            return -3;
        }

        size_t chunk = (remaining > AHCI_MAX_BYTES_PER_PRD) ? AHCI_MAX_BYTES_PER_PRD : remaining;

        cmd_tbl->prdt[entry_count].dba = (uint32_t)(cur_phys & 0xFFFFFFFF);
        cmd_tbl->prdt[entry_count].dbau = (uint32_t)(cur_phys >> 32);
        cmd_tbl->prdt[entry_count].rsv0 = 0;
        cmd_tbl->prdt[entry_count].dbc = (uint32_t)(chunk - 1); /* 0-based */
        cmd_tbl->prdt[entry_count].rsv1 = 0;
        cmd_tbl->prdt[entry_count].i = 0; /* Clear interrupt bit */

        cur_phys += chunk;
        remaining -= chunk;
        entry_count++;
    }

    /* Set interrupt on completion for the last entry */
    if (entry_count > 0) {
        cmd_tbl->prdt[entry_count - 1].i = 1;
    }

    *out_prdtl = entry_count;
    return 0;
}

void ahci_dma_test(void) {
    serial64_print("[AHCI64] Running AHCI DMA Structure Verification...\n");

    ahci_port_dma_t pdma;
    int rc = ahci_port_dma_alloc(&pdma);
    if (rc != 0) {
        serial64_print("[AHCI64] DMA Test Failed: port dma allocation failed\n");
        return;
    }

    /* Verify alignments */
    if ((pdma.cmd_headers_phys & 0x3FF) != 0) {
        serial64_print("[AHCI64] DMA Test Failed: cmd_headers not 1KB aligned\n");
        ahci_port_dma_free(&pdma);
        return;
    }
    if ((pdma.rx_fis_phys & 0xFF) != 0) {
        serial64_print("[AHCI64] DMA Test Failed: rx_fis not 256B aligned\n");
        ahci_port_dma_free(&pdma);
        return;
    }
    if ((pdma.cmd_table0_phys & 0x7F) != 0) {
        serial64_print("[AHCI64] DMA Test Failed: cmd_table0 not 128B aligned\n");
        ahci_port_dma_free(&pdma);
        return;
    }

    /* Test PRDT Builder */
    uint16_t prdtl = 0;
    rc = ahci_dma_build_prdt(0x100000, 8192, pdma.cmd_table0, AHCI_MAX_PRDT_ENTRIES, &prdtl);
    if (rc != 0 || prdtl != 1 || pdma.cmd_table0->prdt[0].dbc != 8191 || pdma.cmd_table0->prdt[0].i != 1) {
        serial64_print("[AHCI64] DMA Test Failed: PRDT build test failed\n");
        ahci_port_dma_free(&pdma);
        return;
    }

    ahci_port_dma_free(&pdma);
    serial64_print("[AHCI64] AHCI DMA Verification: PASSED (Alignments & PRDT Validated)\n");
}

