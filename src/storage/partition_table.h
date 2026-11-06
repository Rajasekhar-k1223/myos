#ifndef PARTITION_TABLE_H
#define PARTITION_TABLE_H

#include "storage.h"

#define MBR_MAX_PARTITIONS 4
#define MBR_SIGNATURE_MAGIC 0xAA55
#define GPT_SIGNATURE_MAGIC "EFI PART"

typedef enum {
    PART_TYPE_EMPTY          = 0x00,
    PART_TYPE_FAT12          = 0x01,
    PART_TYPE_FAT16_SMALL    = 0x04,
    PART_TYPE_EXTENDED       = 0x05,
    PART_TYPE_FAT16          = 0x06,
    PART_TYPE_NTFS_EXFAT     = 0x07,
    PART_TYPE_FAT32          = 0x0B,
    PART_TYPE_FAT32_LBA      = 0x0C,
    PART_TYPE_FAT16_LBA      = 0x0E,
    PART_TYPE_LINUX_SWAP     = 0x82,
    PART_TYPE_LINUX_NATIVE   = 0x83,
    PART_TYPE_LINUX_EXTENDED = 0x85,
    PART_TYPE_LINUX_LVM      = 0x8E,
    PART_TYPE_GPT_PROTECTIVE = 0xEE,
    PART_TYPE_EFI_SYSTEM     = 0xEF
} partition_type_t;

typedef enum {
    TABLE_SCHEME_UNKNOWN = 0,
    TABLE_SCHEME_RAW     = 1, /* No valid partition table signature */
    TABLE_SCHEME_MBR     = 2, /* Master Boot Record */
    TABLE_SCHEME_GPT     = 3  /* GUID Partition Table */
} table_scheme_t;

typedef struct {
    int         index;         /* 0 to 3 */
    int         is_bootable;   /* 1 if 0x80 active, 0 if inactive */
    uint8_t     type_code;     /* Partition type code */
    const char* type_name;     /* Human-readable name */
    uint64_t    start_lba;     /* Starting LBA */
    uint64_t    sector_count;  /* Total sectors */
    uint64_t    end_lba;       /* Ending LBA (inclusive) */
    uint64_t    size_bytes;    /* Size in bytes */
    int         is_valid;      /* 1 if non-empty and well-formed */
    int         has_overlap;   /* 1 if overlaps with another partition */
    int         out_of_bounds; /* 1 if exceeds disk capacity */
} partition_entry_t;

typedef struct {
    table_scheme_t    scheme;
    int               has_valid_mbr_sig;
    int               is_gpt_protective;
    int               is_gpt_valid;
    int               partition_count;
    int               has_errors;
    char              status_summary[128];
    partition_entry_t partitions[MBR_MAX_PARTITIONS];
} partition_info_t;

/* Inspects partition table on device non-destructively */
int         partition_inspect(storage_device_t* dev, partition_info_t* out_info);
const char* partition_type_name(uint8_t type_code);
const char* partition_scheme_name(table_scheme_t scheme);

#endif /* PARTITION_TABLE_H */

