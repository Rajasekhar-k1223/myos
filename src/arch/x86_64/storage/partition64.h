#ifndef ELSEA_ARCH_X86_64_PARTITION64_H
#define ELSEA_ARCH_X86_64_PARTITION64_H

#include "shared/block/block_device.h"

#define PARTITION64_MAX_ENTRIES 8

typedef enum {
    PART_SCHEME_UNKNOWN = 0,
    PART_SCHEME_MBR     = 1,
    PART_SCHEME_GPT     = 2,
    PART_SCHEME_RAW     = 3
} part_scheme_t;

typedef struct {
    uint32_t index;
    uint64_t start_lba;
    uint64_t end_lba;
    uint64_t sector_count;
    uint8_t  mbr_type;
    uint8_t  gpt_type_guid[16];
    bool     is_bootable;
    bool     is_valid;
    bool     is_linux_ext;
    bool     is_esp;
} partition64_entry_t;

typedef struct {
    part_scheme_t       scheme;
    uint32_t            count;
    partition64_entry_t entries[PARTITION64_MAX_ENTRIES];
    int                 root_part_index; /* Index of detected EXT2 root partition */
} partition64_table_t;

int partition64_inspect(block_device_t* dev, partition64_table_t* table);

#endif /* ELSEA_ARCH_X86_64_PARTITION64_H */

