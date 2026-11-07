#ifndef ELSEA_ARCH_X86_64_AHCI_BLOCK64_H
#define ELSEA_ARCH_X86_64_AHCI_BLOCK64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "shared/block/block_device.h"
#include "ahci_port64.h"
#include "ahci_identify64.h"

#define AHCI_BLOCK_BOUNCE_SIZE (64 * 1024) /* 64 KiB bounce buffer */

typedef struct {
    ahci_port_t*         port;
    ahci_identify_info_t info;
    dma_buffer_t         bounce_dma;
    uint32_t             max_sectors_per_io;
} ahci_block_priv_t;

int  ahci_block_init(ahci_port_t* port, const ahci_identify_info_t* info, uint8_t dev_idx,
                     block_device_t* out_dev, ahci_block_priv_t* priv);
void ahci_block_free(block_device_t* dev, ahci_block_priv_t* priv);
int  ahci_block_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf);
int  ahci_block_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf);
int  ahci_block_flush(block_device_t* dev);
int  ahci_block_identify(block_device_t* dev);
int  ahci_block_test(block_device_t* dev);

#endif /* ELSEA_ARCH_X86_64_AHCI_BLOCK64_H */

