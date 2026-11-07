#ifndef ELSEA_ARCH_X86_64_NVME_BLOCK64_H
#define ELSEA_ARCH_X86_64_NVME_BLOCK64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "shared/block/block_device.h"
#include "nvme_queue64.h"
#include "nvme_namespace64.h"

#define NVME_BLOCK_BOUNCE_SIZE (64 * 1024) /* 64 KiB bounce buffer */

typedef struct {
    nvme_queue_pair_t* io_qp;
    nvme_namespace_t   ns;
    dma_buffer_t       bounce_dma;
    uint32_t           max_sectors_per_io;
} nvme_block_priv_t;

int  nvme_block_init(nvme_queue_pair_t* io_qp, const nvme_namespace_t* ns, block_device_t* out_dev);
void nvme_block_free(block_device_t* dev);
int  nvme_block_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf);
int  nvme_block_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf);
int  nvme_block_flush(block_device_t* dev);
int  nvme_block_identify(block_device_t* dev);
int  nvme_block_test(block_device_t* dev);

#endif /* ELSEA_ARCH_X86_64_NVME_BLOCK64_H */

