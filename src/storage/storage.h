#ifndef STORAGE_H
#define STORAGE_H

#include <stdint.h>
#include <stddef.h>

#define STORAGE_MAX_DEVICES 8
#define STORAGE_SECTOR_SIZE_DEFAULT 512

/* Controller types */
typedef enum {
    STORAGE_CTRL_UNKNOWN = 0,
    STORAGE_CTRL_ATA     = 1,
    STORAGE_CTRL_AHCI    = 2,
    STORAGE_CTRL_NVME    = 3
} storage_ctrl_type_t;

/* Device operational status */
typedef enum {
    STORAGE_STATUS_OFFLINE = 0,
    STORAGE_STATUS_ONLINE  = 1,
    STORAGE_STATUS_ERROR   = 2
} storage_status_t;

/* Error return codes */
typedef enum {
    STORAGE_OK            =  0,
    STORAGE_ERR_INVALID   = -1, /* Null pointer or invalid argument */
    STORAGE_ERR_OFFLINE   = -2, /* Device offline or unavailable */
    STORAGE_ERR_BOUNDS    = -3, /* LBA out of bounds / sector overflow */
    STORAGE_ERR_IO        = -4, /* Hardware I/O failure */
    STORAGE_ERR_READONLY  = -5, /* Write attempted on read-only device */
    STORAGE_ERR_VERIFY    = -6, /* Read-back verification mismatch */
    STORAGE_ERR_NOSUPPORT = -7  /* Operation not supported by driver */
} storage_err_t;

typedef struct storage_device storage_device_t;

/* Block device operations vtable */
typedef struct storage_ops {
    int (*read)(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf);
    int (*write)(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf);
    int (*flush)(storage_device_t* dev);
    int (*identify)(storage_device_t* dev);
} storage_ops_t;

/* Block device abstraction */
struct storage_device {
    uint32_t            id;                           /* Numeric device index */
    char                name[16];                     /* Device name (e.g. "sda", "sdb", "nvme0n1") */
    char                model[40];                    /* Inquired model string */
    char                serial[24];                   /* Inquired serial number */
    storage_ctrl_type_t ctrl_type;                    /* ATA, AHCI, NVMe */
    uint64_t            sector_count;                 /* Capacity in logical sectors */
    uint32_t            sector_size;                  /* Sector size in bytes (e.g. 512) */
    int                 can_read;                     /* 1 if read supported */
    int                 can_write;                    /* 1 if write supported */
    int                 can_flush;                    /* 1 if flush cache supported */
    storage_status_t    status;                       /* Device status */
    const storage_ops_t* ops;                         /* Driver operation table */
    void*               driver_priv;                  /* Driver-specific context */
};

/* Core Storage Manager API */
int               storage_initialize(void);
int               storage_device_count(void);
storage_device_t* storage_get_device(int index);
storage_device_t* storage_find_by_name(const char* name);
storage_device_t* storage_find_by_id(uint32_t id);

int               storage_read(storage_device_t* dev, uint64_t lba, uint32_t count, void* buf);
int               storage_write(storage_device_t* dev, uint64_t lba, uint32_t count, const void* buf);
int               storage_flush(storage_device_t* dev);
uint64_t          storage_get_capacity(storage_device_t* dev);
int               storage_verify(storage_device_t* dev, uint64_t lba, uint32_t count, const void* expected_buf);

const char*       storage_ctrl_name(storage_ctrl_type_t type);
const char*       storage_status_name(storage_status_t status);

#endif /* STORAGE_H */

