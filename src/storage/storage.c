#include "storage.h"
#include "string.h"

extern int storage_register_ata(storage_device_t* dev, uint32_t id);
extern int storage_register_ahci(storage_device_t* dev, uint32_t id);
extern int storage_register_nvme(storage_device_t* dev, uint32_t id);

static storage_device_t g_storage_devices[STORAGE_MAX_DEVICES];
static int              g_storage_device_count = 0;
static int              g_storage_initialized  = 0;

int storage_initialize(void) {
    if (g_storage_initialized) {
        return g_storage_device_count;
    }

    g_storage_device_count = 0;
    memset(g_storage_devices, 0, sizeof(g_storage_devices));

    /* 1. Register ATA Primary Device */
    if (g_storage_device_count < STORAGE_MAX_DEVICES) {
        storage_device_t* dev = &g_storage_devices[g_storage_device_count];
        if (storage_register_ata(dev, g_storage_device_count) == STORAGE_OK) {
            g_storage_device_count++;
        }
    }

    /* 2. Register AHCI SATA Device */
    if (g_storage_device_count < STORAGE_MAX_DEVICES) {
        storage_device_t* dev = &g_storage_devices[g_storage_device_count];
        if (storage_register_ahci(dev, g_storage_device_count) == STORAGE_OK) {
            g_storage_device_count++;
        }
    }

    /* 3. Register NVMe Device */
    if (g_storage_device_count < STORAGE_MAX_DEVICES) {
        storage_device_t* dev = &g_storage_devices[g_storage_device_count];
        if (storage_register_nvme(dev, g_storage_device_count) == STORAGE_OK) {
            g_storage_device_count++;
        }
    }

    g_storage_initialized = 1;
    return g_storage_device_count;
}

int storage_device_count(void) {
    if (!g_storage_initialized) {
        storage_initialize();
    }
    return g_storage_device_count;
}

storage_device_t* storage_get_device(int index) {
    if (!g_storage_initialized) {
        storage_initialize();
    }
    if (index < 0 || index >= g_storage_device_count) {
        return NULL;
    }
    return &g_storage_devices[index];
}

storage_device_t* storage_find_by_name(const char* name) {
    if (!name) return NULL;
    if (!g_storage_initialized) storage_initialize();

    for (int i = 0; i < g_storage_device_count; i++) {
        if (strcmp(g_storage_devices[i].name, name) == 0) {
            return &g_storage_devices[i];
        }
    }
    return NULL;
}

storage_device_t* storage_find_by_id(uint32_t id) {
    if (!g_storage_initialized) storage_initialize();

    for (int i = 0; i < g_storage_device_count; i++) {
        if (g_storage_devices[i].id == id) {
            return &g_storage_devices[i];
        }
    }
    return NULL;
}

int storage_read(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (count == 0) return STORAGE_OK;

    /* Bounds and overflow checking */
    if (lba >= dev->sector_count || (lba + count) > dev->sector_count || (lba + count) < lba) {
        return STORAGE_ERR_BOUNDS;
    }

    if (!dev->can_read || !dev->ops || !dev->ops->read) {
        return STORAGE_ERR_NOSUPPORT;
    }

    return dev->ops->read(dev, lba, count, buf);
}

int storage_write(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    if (!dev || !buf) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (count == 0) return STORAGE_OK;

    /* Bounds and overflow checking */
    if (lba >= dev->sector_count || (lba + count) > dev->sector_count || (lba + count) < lba) {
        return STORAGE_ERR_BOUNDS;
    }

    if (!dev->can_write) {
        return STORAGE_ERR_READONLY;
    }

    if (!dev->ops || !dev->ops->write) {
        return STORAGE_ERR_NOSUPPORT;
    }

    return dev->ops->write(dev, lba, count, buf);
}

int storage_flush(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (!dev->can_flush || !dev->ops || !dev->ops->flush) {
        return STORAGE_ERR_NOSUPPORT;
    }
    return dev->ops->flush(dev);
}

uint64_t storage_get_capacity(storage_device_t* dev) {
    if (!dev) return 0;
    return dev->sector_count;
}

int storage_verify(storage_device_t* dev, uint64_t lba, uint32_t count, const void* expected_buf) {
    if (!dev || !expected_buf) return STORAGE_ERR_INVALID;
    if (count == 0) return STORAGE_OK;

    uint8_t temp_buf[512];
    const uint8_t* exp_ptr = (const uint8_t*)expected_buf;

    for (uint32_t i = 0; i < count; i++) {
        uint64_t cur_lba = lba + i;
        int res = storage_read(dev, cur_lba, 1, temp_buf);
        if (res != STORAGE_OK) {
            return res; /* Propagate read failure */
        }
        if (memcmp(temp_buf, exp_ptr + i * dev->sector_size, dev->sector_size) != 0) {
            return STORAGE_ERR_VERIFY;
        }
    }
    return STORAGE_OK;
}

const char* storage_ctrl_name(storage_ctrl_type_t type) {
    switch (type) {
        case STORAGE_CTRL_ATA:  return "ATA / IDE";
        case STORAGE_CTRL_AHCI: return "SATA AHCI";
        case STORAGE_CTRL_NVME: return "PCIe NVMe";
        default:                return "Unknown Controller";
    }
}

const char* storage_status_name(storage_status_t status) {
    switch (status) {
        case STORAGE_STATUS_ONLINE:  return "ONLINE";
        case STORAGE_STATUS_OFFLINE: return "OFFLINE";
        case STORAGE_STATUS_ERROR:   return "ERROR";
        default:                     return "UNKNOWN";
    }
}

