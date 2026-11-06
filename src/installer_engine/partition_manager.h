#ifndef PARTITION_MANAGER_H
#define PARTITION_MANAGER_H

#include <stdint.h>
#include <stddef.h>
#include "storage/storage.h"
#include "storage/partition_table.h"

/* Standard MBR Constants */
#define MBR_PARTITION_BOOTABLE      0x80
#define MBR_PARTITION_NON_BOOTABLE  0x00
#define MBR_DEFAULT_START_LBA       2048U   /* 1 MiB alignment */
#define MBR_MIN_SECTOR_COUNT        524288U /* 256 MiB minimum */

typedef struct {
    uint32_t start_lba;
    uint32_t sector_count;
    uint8_t  type_code;
    uint8_t  bootable;
    uint64_t size_bytes;
    uint32_t size_mb;
} partition_plan_t;

/* Layout & validation */
int partition_manager_create_plan(storage_device_t* dev, partition_plan_t* out_plan);

/* MBR Table Creation & Hardware Flush */
int partition_manager_write_mbr(storage_device_t* dev, const partition_plan_t* plan);

/* Read-back & Verification */
int partition_manager_verify(storage_device_t* dev, const partition_plan_t* expected_plan, partition_info_t* verified_info);

#endif /* PARTITION_MANAGER_H */

