#include "ahci_identify64.h"
#include "ahci_command64.h"
#include "../serial64.h"
#include <string.h>

static void copy_ata_string(const uint16_t* src, size_t word_count, char* dst, size_t dst_len) {
    if (dst_len == 0) return;
    size_t d = 0;
    for (size_t w = 0; w < word_count && (d + 2 < dst_len); w++) {
        uint16_t val = src[w];
        dst[d++] = (char)(val >> 8);
        dst[d++] = (char)(val & 0xFF);
    }
    dst[d] = '\0';

    /* Trim trailing spaces */
    while (d > 0 && (dst[d - 1] == ' ' || dst[d - 1] == '\0')) {
        dst[d - 1] = '\0';
        d--;
    }
}

int ahci_identify_device(ahci_port_t* port, ahci_identify_info_t* out_info) {
    if (!port || !out_info || !port->dma_ready) return -1;
    memset(out_info, 0, sizeof(*out_info));

    dma_buffer_t id_dma;
    int rc = dma64_alloc(512, 512, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &id_dma);
    if (rc != 0) {
        serial64_printf("[AHCI64] Failed to allocate DMA buffer for IDENTIFY: rc=%d\n", (uint64_t)rc);
        return rc;
    }

    rc = ahci_cmd_identify(port, id_dma.physical_address);
    if (rc != 0) {
        serial64_printf("[AHCI64] IDENTIFY DEVICE failed on Port %u: rc=%d\n", (uint64_t)port->port_num, (uint64_t)rc);
        dma64_free(&id_dma);
        return rc;
    }

    const uint16_t* words = (const uint16_t*)id_dma.virtual_address;

    /* Extract strings */
    copy_ata_string(&words[10], 10, out_info->serial, sizeof(out_info->serial));
    copy_ata_string(&words[23], 4,  out_info->firmware, sizeof(out_info->firmware));
    copy_ata_string(&words[27], 20, out_info->model, sizeof(out_info->model));

    /* 48-bit LBA capability check (Word 83 bit 10) */
    if (words[83] & (1 << 10)) {
        out_info->lba48_supported = true;
        out_info->sector_count = ((uint64_t)words[103] << 48) |
                                 ((uint64_t)words[102] << 32) |
                                 ((uint64_t)words[101] << 16) |
                                 ((uint64_t)words[100]);
    } else {
        out_info->lba48_supported = false;
        out_info->sector_count = ((uint32_t)words[61] << 16) | (uint32_t)words[60];
    }

    /* Sector size check (Word 106) */
    uint16_t w106 = words[106];
    if ((w106 & 0xC000) == 0x4000 && (w106 & (1 << 12))) {
        uint32_t sec_words = ((uint32_t)words[118] << 16) | words[117];
        out_info->sector_size = sec_words * 2;
    } else {
        out_info->sector_size = 512;
    }

    if (out_info->sector_size == 0) {
        out_info->sector_size = 512;
    }

    out_info->capacity_bytes = out_info->sector_count * out_info->sector_size;

    dma64_free(&id_dma);
    return 0;
}

