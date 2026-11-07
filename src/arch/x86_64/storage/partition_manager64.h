#ifndef ELSEA_ARCH_X86_64_PARTITION_MANAGER64_H
#define ELSEA_ARCH_X86_64_PARTITION_MANAGER64_H

#include "shared/block/block_device.h"
#include "partition64.h"

#define PART_MGR_MAX_DISKS 8
#define PART_MGR_MAX_PARTS 16

/* Standard IEEE 802.3 CRC32 implementation */
uint32_t partition_manager_crc32(const void* data, size_t length);

typedef struct {
    block_device_t*     dev;
    part_scheme_t       scheme;
    bool                gpt_valid;
    bool                gpt_header_crc_ok;
    bool                gpt_entries_crc_ok;
    uint32_t            partition_count;
    partition64_entry_t partitions[PART_MGR_MAX_PARTS];
} disk_partition_info_t;

typedef struct {
    uint32_t              disk_count;
    disk_partition_info_t disks[PART_MGR_MAX_DISKS];
} partition_manager_state_t;

int                               partition_manager_init(void);
int                               partition_manager_scan_device(block_device_t* dev, disk_partition_info_t* out_info);
int                               partition_manager_scan_all(void);
const partition_manager_state_t*  partition_manager_get_state(void);
const disk_partition_info_t*      partition_manager_get_disk_info(const char* dev_name);
const partition64_entry_t*        partition_manager_find_partition(const char* dev_name, uint32_t part_index);

#endif /* ELSEA_ARCH_X86_64_PARTITION_MANAGER64_H */

