#ifndef ELSEA_ARCH_X86_64_NVME_PRP64_H
#define ELSEA_ARCH_X86_64_NVME_PRP64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../../memory/dma64.h"

#define NVME_DEFAULT_PAGE_SIZE 4096
#define NVME_MAX_PRP_ENTRIES   512

typedef struct {
    uint64_t prp1;
    uint64_t prp2;
    dma_buffer_t prp_list_dma;
    bool     uses_prp_list;
    uint32_t entry_count;
} nvme_prp_descriptor_t;

int  nvme_prp_build(uint64_t phys_buf, size_t length, uint32_t page_size, nvme_prp_descriptor_t* out_desc);
void nvme_prp_free(nvme_prp_descriptor_t* desc);
bool nvme_prp_validate(const nvme_prp_descriptor_t* desc, size_t length, uint32_t page_size);
void nvme_prp_test(void);

#endif /* ELSEA_ARCH_X86_64_NVME_PRP64_H */

