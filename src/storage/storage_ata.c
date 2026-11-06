#include "storage.h"
#include "ata.h"
#include "string.h"

#define ATA_DEFAULT_SECTOR_COUNT 65536ULL /* 32MB standard disk image */

static int storage_ata_read(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    uint8_t* ptr = (uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t cur_lba = (uint32_t)(lba + i);
        if (ata_read_sector(cur_lba, ptr + i * 512) != 0) {
            return STORAGE_ERR_IO;
        }
    }
    return STORAGE_OK;
}

static int storage_ata_write(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (lba + count > dev->sector_count || lba + count < lba) return STORAGE_ERR_BOUNDS;

    const uint8_t* ptr = (const uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t cur_lba = (uint32_t)(lba + i);
        /* Cast const void* buffer appropriately */
        if (ata_write_sector(cur_lba, (uint8_t*)(ptr + i * 512)) != 0) {
            return STORAGE_ERR_IO;
        }
    }
    return STORAGE_OK;
}

static int storage_ata_flush(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (ata_flush() != 0) return STORAGE_ERR_IO;
    return STORAGE_OK;
}

static int storage_ata_identify(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;

    ata_device_info_t info;
    memset(&info, 0, sizeof(info));
    if (ata_get_device_info(&info) == 0) {
        dev->sector_count = info.sector_count;
        dev->sector_size  = info.sector_size ? info.sector_size : 512;
        dev->can_read     = 1;
        dev->can_write    = 1;
        dev->can_flush    = info.supports_flush;
        dev->status       = STORAGE_STATUS_ONLINE;
        dev->ctrl_type    = STORAGE_CTRL_ATA;
        strncpy(dev->model, info.model[0] ? info.model : "ATA Harddisk", sizeof(dev->model) - 1);
        strncpy(dev->serial, info.serial[0] ? info.serial : "QM00001", sizeof(dev->serial) - 1);
    } else {
        dev->sector_count = ATA_DEFAULT_SECTOR_COUNT;
        dev->sector_size  = 512;
        dev->can_read     = 1;
        dev->can_write    = 1;
        dev->can_flush    = 1;
        dev->status       = STORAGE_STATUS_ONLINE;
        dev->ctrl_type    = STORAGE_CTRL_ATA;
        strncpy(dev->model, "QEMU ATA Harddisk (IDE Master)", sizeof(dev->model) - 1);
        strncpy(dev->serial, "QM00001", sizeof(dev->serial) - 1);
    }
    return STORAGE_OK;
}

static const storage_ops_t ata_ops = {
    .read     = storage_ata_read,
    .write    = storage_ata_write,
    .flush    = storage_ata_flush,
    .identify = storage_ata_identify
};

int storage_register_ata(storage_device_t* dev, uint32_t id) {
    if (!dev) return STORAGE_ERR_INVALID;
    memset(dev, 0, sizeof(*dev));
    dev->id = id;
    strncpy(dev->name, "sda", sizeof(dev->name) - 1);
    dev->ops = &ata_ops;

    /* Initialize controller */
    if (!ata_init()) {
        dev->status = STORAGE_STATUS_OFFLINE;
        return STORAGE_ERR_OFFLINE;
    }

    return storage_ata_identify(dev);
}

