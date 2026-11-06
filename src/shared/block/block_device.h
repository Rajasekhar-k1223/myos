#ifndef ELSEA_SHARED_BLOCK_DEVICE_H
#define ELSEA_SHARED_BLOCK_DEVICE_H

#include "shared/types64.h"

#define BLOCK_SECTOR_SIZE_DEFAULT 512
#define BLOCK_MAX_DEVICES         4

typedef enum {
    BLOCK_OK            =  0,
    BLOCK_ERR_INVALID   = -1, /* Null device pointer or null buffer */
    BLOCK_ERR_BOUNDS    = -2, /* LBA out of bounds or arithmetic overflow */
    BLOCK_ERR_IO        = -3, /* Hardware I/O failure or device error */
    BLOCK_ERR_TIMEOUT   = -4, /* BSY or DRQ timeout */
    BLOCK_ERR_READONLY  = -5, /* Write attempted on read-only device */
    BLOCK_ERR_NOSUPPORT = -6  /* Operation unsupported */
} block_err_t;

typedef enum {
    BLOCK_DEV_UNKNOWN = 0,
    BLOCK_DEV_ATA     = 1,
    BLOCK_DEV_AHCI    = 2,
    BLOCK_DEV_NVME    = 3
} block_dev_type_t;

typedef struct block_device block_device_t;

typedef struct block_device_ops {
    int (*read)(block_device_t* dev, uint64_t lba, uint32_t count, void* buf);
    int (*write)(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf);
    int (*flush)(block_device_t* dev);
    int (*identify)(block_device_t* dev);
} block_device_ops_t;

struct block_device {
    uint32_t                id;
    char                    name[16];        /* e.g. "sda" */
    char                    model[40];
    char                    serial[24];
    block_dev_type_t        type;
    uint64_t                sector_count;
    uint32_t                sector_size;
    bool                    is_online;
    bool                    read_only;
    const block_device_ops_t* ops;
    void*                   driver_data;
};

static inline bool block_device_check_bounds(const block_device_t* dev, uint64_t lba, uint32_t count) {
    if (!dev || count == 0) return false;
    /* Overflow check: lba + count must not wrap around 64 bits */
    if (lba + count < lba) return false;
    /* Capacity check */
    if (lba + count > dev->sector_count) return false;
    return true;
}

int  block_register_device(block_device_t* dev);
block_device_t* block_get_device(uint32_t index);
uint32_t block_get_device_count(void);

#endif /* ELSEA_SHARED_BLOCK_DEVICE_H */

