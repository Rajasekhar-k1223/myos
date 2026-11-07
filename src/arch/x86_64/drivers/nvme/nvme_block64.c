#include "nvme_block64.h"
#include "nvme_prp64.h"
#include "../serial64.h"
#include <string.h>

static nvme_block_priv_t s_nvme_priv;

static const block_device_ops_t s_nvme_ops = {
    .read     = nvme_block_read,
    .write    = nvme_block_write,
    .flush    = nvme_block_flush,
    .identify = nvme_block_identify
};

int nvme_block_init(nvme_queue_pair_t* io_qp, const nvme_namespace_t* ns, block_device_t* out_dev) {
    if (!io_qp || !ns || !out_dev) {
        return -1;
    }

    memset(&s_nvme_priv, 0, sizeof(s_nvme_priv));
    s_nvme_priv.io_qp = io_qp;
    s_nvme_priv.ns = *ns;

    int rc = dma64_alloc(NVME_BLOCK_BOUNCE_SIZE, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &s_nvme_priv.bounce_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate bounce DMA buffer: rc=%d\n", rc);
        return rc;
    }

    uint32_t sec_size = (ns->block_size > 0) ? ns->block_size : 512;
    s_nvme_priv.max_sectors_per_io = NVME_BLOCK_BOUNCE_SIZE / sec_size;
    if (s_nvme_priv.max_sectors_per_io == 0) {
        s_nvme_priv.max_sectors_per_io = 1;
    }

    memset(out_dev, 0, sizeof(block_device_t));
    out_dev->id = 1;
    strncpy(out_dev->name, "nvme0n1", sizeof(out_dev->name) - 1);
    strncpy(out_dev->model, "ELSEA NVMe Storage", sizeof(out_dev->model) - 1);
    strncpy(out_dev->serial, "NVME0001", sizeof(out_dev->serial) - 1);
    out_dev->type = BLOCK_DEV_NVME;
    out_dev->state = BLOCK_STATE_READY;
    out_dev->sector_count = ns->block_count;
    out_dev->sector_size = sec_size;
    out_dev->is_online = true;
    out_dev->read_only = true; /* STRICT READ-ONLY ENFORCEMENT */
    out_dev->ops = &s_nvme_ops;
    out_dev->driver_data = &s_nvme_priv;

    serial64_printf("[NVME64] Registered block device '%s' (Capacity: %u blocks, %u bytes/sector, READ-ONLY)\n",
                    out_dev->name, (uint64_t)out_dev->sector_count, (uint64_t)out_dev->sector_size);
    return 0;
}

void nvme_block_free(block_device_t* dev) {
    if (!dev) return;
    if (s_nvme_priv.bounce_dma.virtual_address) {
        dma64_free(&s_nvme_priv.bounce_dma);
    }
    memset(&s_nvme_priv, 0, sizeof(s_nvme_priv));
    memset(dev, 0, sizeof(block_device_t));
}

int nvme_block_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) {
        return BLOCK_ERR_INVALID;
    }
    if (count == 0) {
        return BLOCK_OK;
    }
    if (!block_device_check_bounds(dev, lba, count)) {
        serial64_printf("[NVME64] Read bounds error: LBA=%u, count=%u, capacity=%u\n",
                        (uint64_t)lba, (uint64_t)count, (uint64_t)dev->sector_count);
        return BLOCK_ERR_BOUNDS;
    }

    nvme_block_priv_t* priv = (nvme_block_priv_t*)dev->driver_data;
    if (!priv || !priv->io_qp || !priv->bounce_dma.virtual_address) {
        return BLOCK_ERR_IO;
    }

    uint64_t cur_lba = lba;
    uint32_t remaining = count;
    uint8_t* out_ptr = (uint8_t*)buf;

    while (remaining > 0) {
        uint32_t chunk = (remaining > priv->max_sectors_per_io) ? priv->max_sectors_per_io : remaining;
        uint32_t chunk_bytes = chunk * dev->sector_size;

        nvme_prp_descriptor_t prp;
        int prp_rc = nvme_prp_build(priv->bounce_dma.physical_address, chunk_bytes, 4096, &prp);
        if (prp_rc != 0) {
            serial64_printf("[NVME64] Read PRP build failed: rc=%d\n", prp_rc);
            return BLOCK_ERR_IO;
        }

        nvme_sqe_t cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.opc = 0x02; /* NVMe Read */
        cmd.nsid = priv->ns.nsid;
        cmd.prp1 = prp.prp1;
        cmd.prp2 = prp.prp2;
        cmd.cdw10 = (uint32_t)(cur_lba & 0xFFFFFFFF);
        cmd.cdw11 = (uint32_t)(cur_lba >> 32);
        cmd.cdw12 = (chunk - 1); /* 0-based number of blocks */

        nvme_cqe_t cqe;
        int rc = nvme_submit_sync(priv->io_qp, &cmd, &cqe, 5000);
        nvme_prp_free(&prp);

        if (rc != 0) {
            serial64_printf("[NVME64] I/O Read error on LBA %u count %u: rc=%d\n", (uint64_t)cur_lba, (uint64_t)chunk, (uint64_t)rc);
            return BLOCK_ERR_IO;
        }

        memcpy(out_ptr, priv->bounce_dma.virtual_address, chunk_bytes);

        cur_lba += chunk;
        remaining -= chunk;
        out_ptr += chunk_bytes;
    }

    return BLOCK_OK;
}

int nvme_block_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    (void)buf;
    /* Strict Read-Only Policy: reject all writes immediately */
    serial64_printf("[NVME64] Write rejected: Device '%s' is READ-ONLY (LBA=%u, count=%u)\n",
                    dev ? dev->name : "unknown", (uint64_t)lba, (uint64_t)count);
    return BLOCK_ERR_READONLY;
}

int nvme_block_flush(block_device_t* dev) {
    (void)dev;
    return BLOCK_OK;
}

int nvme_block_identify(block_device_t* dev) {
    (void)dev;
    return BLOCK_OK;
}

int nvme_block_test(block_device_t* dev) {
    if (!dev) return -1;
    serial64_printf("[NVME64] Running NVMe Block Driver Self-Test on '%s'...\n", dev->name);

    /* 1. Test Single Sector Read */
    uint8_t sector_buf[512];
    memset(sector_buf, 0, sizeof(sector_buf));
    int rc = dev->ops->read(dev, 0, 1, sector_buf);
    if (rc != BLOCK_OK) {
        serial64_printf("[NVME64] Block Test 1 Failed: Read LBA 0 returned %d\n", rc);
        return -1;
    }

    /* 2. Test Write Rejection */
    rc = dev->ops->write(dev, 0, 1, sector_buf);
    if (rc != BLOCK_ERR_READONLY) {
        serial64_printf("[NVME64] Block Test 2 Failed: Write should be rejected with BLOCK_ERR_READONLY, got %d\n", rc);
        return -2;
    }

    /* 3. Test Bounds Checking */
    rc = dev->ops->read(dev, dev->sector_count + 100, 1, sector_buf);
    if (rc != BLOCK_ERR_BOUNDS) {
        serial64_printf("[NVME64] Block Test 3 Failed: Out-of-bounds read should return BLOCK_ERR_BOUNDS, got %d\n", rc);
        return -3;
    }

    serial64_printf("[NVME64] Block Driver Self-Test: PASSED (Read OK, Read-Only Enforced, Bounds Checked)\n");
    return 0;
}
