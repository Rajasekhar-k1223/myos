#include "nvme_prp64.h"
#include "../serial64.h"
#include <string.h>

int nvme_prp_build(uint64_t phys_buf, size_t length, uint32_t page_size, nvme_prp_descriptor_t* out_desc) {
    if (!out_desc || length == 0) {
        return -1;
    }
    if (page_size == 0) {
        page_size = NVME_DEFAULT_PAGE_SIZE;
    }

    memset(out_desc, 0, sizeof(nvme_prp_descriptor_t));
    out_desc->prp1 = phys_buf;

    uint64_t page_offset = phys_buf & (page_size - 1);
    uint64_t first_page_bytes = page_size - page_offset;

    if (length <= first_page_bytes) {
        out_desc->prp2 = 0;
        out_desc->uses_prp_list = false;
        out_desc->entry_count = 1;
        return 0;
    }

    uint64_t remaining_bytes = length - first_page_bytes;
    uint64_t second_page_phys = phys_buf + first_page_bytes;

    if (remaining_bytes <= page_size) {
        out_desc->prp2 = second_page_phys;
        out_desc->uses_prp_list = false;
        out_desc->entry_count = 2;
        return 0;
    }

    /* Multi-page requires PRP List */
    uint32_t num_entries = (remaining_bytes + page_size - 1) / page_size;
    if (num_entries > NVME_MAX_PRP_ENTRIES) {
        serial64_printf("[NVME64] Error: Transfer requires %u PRP entries, exceeds limit %u\n",
                        num_entries, NVME_MAX_PRP_ENTRIES);
        return -2;
    }

    int rc = dma64_alloc(page_size, page_size, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &out_desc->prp_list_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate PRP list DMA buffer: rc=%d\n", rc);
        return rc;
    }

    uint64_t* prp_list = (uint64_t*)out_desc->prp_list_dma.virtual_address;
    for (uint32_t i = 0; i < num_entries; i++) {
        prp_list[i] = second_page_phys + ((uint64_t)i * page_size);
    }

    out_desc->prp2 = out_desc->prp_list_dma.physical_address;
    out_desc->uses_prp_list = true;
    out_desc->entry_count = 1 + num_entries;
    return 0;
}

void nvme_prp_free(nvme_prp_descriptor_t* desc) {
    if (!desc) {
        return;
    }
    if (desc->uses_prp_list && desc->prp_list_dma.virtual_address != NULL) {
        dma64_free(&desc->prp_list_dma);
        desc->uses_prp_list = false;
        desc->prp2 = 0;
    }
}

bool nvme_prp_validate(const nvme_prp_descriptor_t* desc, size_t length, uint32_t page_size) {
    if (!desc || desc->prp1 == 0 || length == 0) {
        return false;
    }
    if (page_size == 0) {
        page_size = NVME_DEFAULT_PAGE_SIZE;
    }

    uint64_t page_offset = desc->prp1 & (page_size - 1);
    uint64_t first_page_bytes = page_size - page_offset;

    if (length <= first_page_bytes) {
        return (desc->prp2 == 0 && !desc->uses_prp_list);
    }

    uint64_t remaining_bytes = length - first_page_bytes;
    if (remaining_bytes <= page_size) {
        return (desc->prp2 != 0 && !desc->uses_prp_list && ((desc->prp2 & (page_size - 1)) == 0));
    }

    /* Multi-page */
    if (!desc->uses_prp_list || desc->prp2 == 0 || (desc->prp2 & (page_size - 1)) != 0) {
        return false;
    }

    return true;
}

void nvme_prp_test(void) {
    serial64_printf("[NVME64] Running PRP64 Builder Unit Tests...\n");
    nvme_prp_descriptor_t desc;

    /* Test 1: Single-page transfer (512 bytes) */
    int rc = nvme_prp_build(0x100000, 512, 4096, &desc);
    if (rc != 0 || desc.prp1 != 0x100000 || desc.prp2 != 0 || desc.uses_prp_list != false) {
        serial64_printf("[NVME64] PRP Test 1 Failed!\n");
        return;
    }
    if (!nvme_prp_validate(&desc, 512, 4096)) {
        serial64_printf("[NVME64] PRP Test 1 Validation Failed!\n");
        return;
    }
    nvme_prp_free(&desc);

    /* Test 2: Two-page transfer (8192 bytes aligned) */
    rc = nvme_prp_build(0x200000, 8192, 4096, &desc);
    if (rc != 0 || desc.prp1 != 0x200000 || desc.prp2 != 0x201000 || desc.uses_prp_list != false) {
        serial64_printf("[NVME64] PRP Test 2 Failed!\n");
        return;
    }
    if (!nvme_prp_validate(&desc, 8192, 4096)) {
        serial64_printf("[NVME64] PRP Test 2 Validation Failed!\n");
        return;
    }
    nvme_prp_free(&desc);

    /* Test 3: Multi-page transfer (16384 bytes, requires PRP list) */
    rc = nvme_prp_build(0x300000, 16384, 4096, &desc);
    if (rc != 0 || desc.prp1 != 0x300000 || desc.uses_prp_list != true || desc.prp2 == 0) {
        serial64_printf("[NVME64] PRP Test 3 Failed!\n");
        return;
    }
    if (!nvme_prp_validate(&desc, 16384, 4096)) {
        serial64_printf("[NVME64] PRP Test 3 Validation Failed!\n");
        return;
    }
    uint64_t* list = (uint64_t*)desc.prp_list_dma.virtual_address;
    if (list[0] != 0x301000 || list[1] != 0x302000 || list[2] != 0x303000) {
        serial64_printf("[NVME64] PRP Test 3 List Verification Failed!\n");
        return;
    }
    nvme_prp_free(&desc);
    if (desc.uses_prp_list != false) {
        serial64_printf("[NVME64] PRP Test 3 Free Verification Failed!\n");
        return;
    }

    serial64_printf("[NVME64] PRP64 Unit Test: PASSED (Single, Two-Page, Multi-Page)\n");
}
