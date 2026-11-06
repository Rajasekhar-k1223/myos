#include "storage.h"
#include "nvme.h"
#include "string.h"

#define NVME_DEFAULT_SECTOR_COUNT 16384ULL /* 8MB standard nvme_disk.img */

static int storage_nvme_read(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    uint8_t* ptr = (uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t cur_lba = lba + i;
        if (nvme_read_sector(cur_lba, ptr + i * 512) != 1) {
            return STORAGE_ERR_IO;
        }
    }
    return STORAGE_OK;
}

static int storage_nvme_write(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    const uint8_t* ptr = (const uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t cur_lba = lba + i;
        if (nvme_write_sector(cur_lba, ptr + i * 512) != 1) {
            return STORAGE_ERR_IO;
        }
    }
    return STORAGE_OK;
}

static int storage_nvme_flush(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (!nvme_flush()) return STORAGE_ERR_IO;
    return STORAGE_OK;
}

static int storage_nvme_identify(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    dev->sector_count = NVME_DEFAULT_SECTOR_COUNT;
    dev->sector_size  = 512;
    dev->can_read     = 1;
    dev->can_write    = 1;
    dev->can_flush    = 1;
    dev->status       = STORAGE_STATUS_ONLINE;
    dev->ctrl_type    = STORAGE_CTRL_NVME;

    strncpy(dev->model, "NVMe Solid-State Storage Controller", sizeof(dev->model) - 1);
    strncpy(dev->serial, "deadbeef", sizeof(dev->serial) - 1);
    return STORAGE_OK;
}

static const storage_ops_t nvme_ops = {
    .read     = storage_nvme_read,
    .write    = storage_nvme_write,
    .flush    = storage_nvme_flush,
    .identify = storage_nvme_identify
};

int storage_register_nvme(storage_device_t* dev, uint32_t id) {
    if (!dev) return STORAGE_ERR_INVALID;
    memset(dev, 0, sizeof(*dev));
    dev->id = id;
    strncpy(dev->name, "nvme0n1", sizeof(dev->name) - 1);
    dev->ops = &nvme_ops;

    /* nvme_init initializes controller */
    nvme_init();

    return storage_nvme_identify(dev);
}

