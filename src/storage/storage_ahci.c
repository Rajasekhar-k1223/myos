#include "storage.h"
#include "ahci.h"
#include "string.h"

#define AHCI_DEFAULT_SECTOR_COUNT 65536ULL /* 32MB standard disk image */

static int storage_ahci_read(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    /* ahci_read takes uint32_t lba, uint32_t count, void* buf */
    if (ahci_read((uint32_t)lba, count, buf) != 1) {
        return STORAGE_ERR_IO;
    }
    return STORAGE_OK;
}

static int storage_ahci_write(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    /* ahci_write takes uint32_t lba, uint32_t count, void* buf */
    if (ahci_write((uint32_t)lba, count, (void*)buf) != 1) {
        return STORAGE_ERR_IO;
    }
    return STORAGE_OK;
}

static int storage_ahci_flush(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (!ahci_flush()) return STORAGE_ERR_IO;
    return STORAGE_OK;
}

static int storage_ahci_identify(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    dev->sector_count = AHCI_DEFAULT_SECTOR_COUNT;
    dev->sector_size  = 512;
    dev->can_read     = 1;
    dev->can_write    = 1;
    dev->can_flush    = 1;
    dev->status       = STORAGE_STATUS_ONLINE;
    dev->ctrl_type    = STORAGE_CTRL_AHCI;

    strncpy(dev->model, "AHCI SATA Controller Drive", sizeof(dev->model) - 1);
    strncpy(dev->serial, "AHCI0001", sizeof(dev->serial) - 1);
    return STORAGE_OK;
}

static const storage_ops_t ahci_ops = {
    .read     = storage_ahci_read,
    .write    = storage_ahci_write,
    .flush    = storage_ahci_flush,
    .identify = storage_ahci_identify
};

int storage_register_ahci(storage_device_t* dev, uint32_t id) {
    if (!dev) return STORAGE_ERR_INVALID;
    memset(dev, 0, sizeof(*dev));
    dev->id = id;
    strncpy(dev->name, "sdb", sizeof(dev->name) - 1);
    dev->ops = &ahci_ops;

    /* ahci_init initializes controller */
    ahci_init();

    return storage_ahci_identify(dev);
}

