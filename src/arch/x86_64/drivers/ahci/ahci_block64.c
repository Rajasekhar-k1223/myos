#include "ahci_block64.h"
#include "ahci_command64.h"
#include "../serial64.h"
#include <string.h>

static const block_device_ops_t s_ahci_block_ops = {
    .read     = ahci_block_read,
    .write    = ahci_block_write,
    .flush    = ahci_block_flush,
    .identify = ahci_block_identify
};

int ahci_block_init(ahci_port_t* port, const ahci_identify_info_t* info, uint8_t dev_idx,
                     block_device_t* out_dev, ahci_block_priv_t* priv) {
    if (!port || !info || !out_dev || !priv) return -1;
    memset(priv, 0, sizeof(*priv));
    priv->port = port;
    priv->info = *info;

    /* Allocate 64 KiB physical DMA bounce buffer */
    int rc = dma64_alloc(AHCI_BLOCK_BOUNCE_SIZE, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &priv->bounce_dma);
    if (rc != 0 || priv->bounce_dma.virtual_address == NULL) {
        serial64_printf("[AHCI64] Failed to allocate bounce DMA buffer for ahci%u: rc=%d\n",
                        (uint64_t)dev_idx, (uint64_t)rc);
        return rc;
    }

    uint32_t sec_size = (info->sector_size > 0) ? info->sector_size : 512;
    priv->max_sectors_per_io = AHCI_BLOCK_BOUNCE_SIZE / sec_size;
    if (priv->max_sectors_per_io == 0) priv->max_sectors_per_io = 1;

    memset(out_dev, 0, sizeof(*out_dev));
    out_dev->id = 10 + dev_idx;
    out_dev->name[0] = 'a';
    out_dev->name[1] = 'h';
    out_dev->name[2] = 'c';
    out_dev->name[3] = 'i';
    out_dev->name[4] = (char)('0' + dev_idx);
    out_dev->name[5] = '\0';

    strncpy(out_dev->model, info->model, sizeof(out_dev->model) - 1);
    strncpy(out_dev->serial, info->serial, sizeof(out_dev->serial) - 1);
    out_dev->type = BLOCK_DEV_AHCI;
    out_dev->state = BLOCK_STATE_READY;
    out_dev->sector_count = info->sector_count;
    out_dev->sector_size = sec_size;
    out_dev->is_online = true;
    out_dev->read_only = true; /* STRICT READ-ONLY ENFORCEMENT */
    out_dev->ops = &s_ahci_block_ops;
    out_dev->driver_data = priv;

    serial64_printf("[AHCI64] Registered block device '%s' (Capacity: %u blocks, %u bytes/sector, READ-ONLY)\n",
                    out_dev->name, (uint64_t)out_dev->sector_count, (uint64_t)out_dev->sector_size);
    return 0;
}

void ahci_block_free(block_device_t* dev, ahci_block_priv_t* priv) {
    if (!dev || !priv) return;
    if (priv->bounce_dma.virtual_address) {
        dma64_free(&priv->bounce_dma);
    }
    memset(priv, 0, sizeof(*priv));
    memset(dev, 0, sizeof(*dev));
}

int ahci_block_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return BLOCK_ERR_INVALID;
    if (count == 0) return BLOCK_OK;
    if (!block_device_check_bounds(dev, lba, count)) {
        serial64_printf("[AHCI64] Read bounds error: LBA=%u, count=%u, capacity=%u\n",
                        (uint64_t)lba, (uint64_t)count, (uint64_t)dev->sector_count);
        return BLOCK_ERR_BOUNDS;
    }

    ahci_block_priv_t* priv = (ahci_block_priv_t*)dev->driver_data;
    if (!priv || !priv->port || !priv->bounce_dma.virtual_address) {
        return BLOCK_ERR_IO;
    }

    uint64_t cur_lba = lba;
    uint32_t remaining = count;
    uint8_t* out_ptr = (uint8_t*)buf;

    while (remaining > 0) {
        uint32_t chunk = (remaining > priv->max_sectors_per_io) ? priv->max_sectors_per_io : remaining;
        uint32_t chunk_bytes = chunk * dev->sector_size;

        int rc = ahci_cmd_read_dma_ext(priv->port, cur_lba, chunk,
                                       priv->bounce_dma.physical_address, chunk_bytes);
        if (rc != 0) {
            serial64_printf("[AHCI64] I/O Read error on %s (LBA %u count %u): rc=%d\n",
                            dev->name, (uint64_t)cur_lba, (uint64_t)chunk, (uint64_t)rc);
            return BLOCK_ERR_IO;
        }

        memcpy(out_ptr, priv->bounce_dma.virtual_address, chunk_bytes);

        cur_lba += chunk;
        remaining -= chunk;
        out_ptr += chunk_bytes;
    }

    return BLOCK_OK;
}

int ahci_block_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    (void)buf;
    /* Strict Read-Only Policy: reject all writes immediately */
    serial64_printf("[AHCI64] Write rejected: Device '%s' is READ-ONLY (LBA=%u, count=%u)\n",
                    dev ? dev->name : "unknown", (uint64_t)lba, (uint64_t)count);
    return BLOCK_ERR_READONLY;
}

int ahci_block_flush(block_device_t* dev) {
    (void)dev;
    return BLOCK_OK;
}

int ahci_block_identify(block_device_t* dev) {
    (void)dev;
    return BLOCK_OK;
}

int ahci_block_test(block_device_t* dev) {
    if (!dev) return -1;
    serial64_printf("[AHCI64] Running AHCI Block Driver Self-Test on '%s'...\n", dev->name);

    /* 1. Test Single Sector Read */
    uint8_t sector_buf[512];
    memset(sector_buf, 0, sizeof(sector_buf));
    int rc = dev->ops->read(dev, 0, 1, sector_buf);
    if (rc != BLOCK_OK) {
        serial64_printf("[AHCI64] Block Test 1 Failed: Read LBA 0 returned %d\n", (uint64_t)rc);
        return -1;
    }

    /* 2. Test Write Rejection */
    rc = dev->ops->write(dev, 0, 1, sector_buf);
    if (rc != BLOCK_ERR_READONLY) {
        serial64_printf("[AHCI64] Block Test 2 Failed: Write should be rejected with BLOCK_ERR_READONLY, got %d\n", (uint64_t)rc);
        return -2;
    }

    /* 3. Test Bounds Checking */
    rc = dev->ops->read(dev, dev->sector_count + 100, 1, sector_buf);
    if (rc != BLOCK_ERR_BOUNDS) {
        serial64_printf("[AHCI64] Block Test 3 Failed: Out-of-bounds read should return BLOCK_ERR_BOUNDS, got %d\n", (uint64_t)rc);
        return -3;
    }

    serial64_printf("[AHCI64] Block Driver Self-Test: PASSED on '%s' (Read OK, Read-Only Enforced, Bounds Checked)\n", dev->name);
    return 0;
}

