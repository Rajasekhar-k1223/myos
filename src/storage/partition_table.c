#include "partition_table.h"
#include "string.h"
#include "stdio.h"

const char* partition_type_name(uint8_t type_code) {
    switch (type_code) {
        case PART_TYPE_EMPTY:          return "Empty / Unused";
        case PART_TYPE_FAT12:          return "FAT12";
        case PART_TYPE_FAT16_SMALL:    return "FAT16 (<32MB)";
        case PART_TYPE_EXTENDED:       return "Extended Partition";
        case PART_TYPE_FAT16:          return "FAT16";
        case PART_TYPE_NTFS_EXFAT:     return "NTFS / exFAT";
        case PART_TYPE_FAT32:          return "FAT32 (CHS)";
        case PART_TYPE_FAT32_LBA:      return "FAT32 (LBA)";
        case PART_TYPE_FAT16_LBA:      return "FAT16 (LBA)";
        case PART_TYPE_LINUX_SWAP:     return "Linux Swap";
        case PART_TYPE_LINUX_NATIVE:   return "Linux Ext2/Ext3/Ext4 Native";
        case PART_TYPE_LINUX_EXTENDED: return "Linux Extended";
        case PART_TYPE_LINUX_LVM:      return "Linux LVM";
        case PART_TYPE_GPT_PROTECTIVE: return "GPT Protective Partition";
        case PART_TYPE_EFI_SYSTEM:     return "EFI System Partition (ESP)";
        default:                       return "Unknown Partition Type";
    }
}

const char* partition_scheme_name(table_scheme_t scheme) {
    switch (scheme) {
        case TABLE_SCHEME_MBR: return "Master Boot Record (MBR)";
        case TABLE_SCHEME_GPT: return "GUID Partition Table (GPT)";
        case TABLE_SCHEME_RAW: return "Unpartitioned / RAW Device";
        default:               return "Unknown Partition Scheme";
    }
}

int partition_inspect(storage_device_t* dev, partition_info_t* out_info) {
    if (!dev || !out_info) return STORAGE_ERR_INVALID;
    memset(out_info, 0, sizeof(*out_info));

    uint8_t mbr_buf[512];
    int err = storage_read(dev, 0, 1, mbr_buf);
    if (err != STORAGE_OK) {
        snprintf(out_info->status_summary, sizeof(out_info->status_summary),
                 "Error reading LBA 0 from device %s", dev->name);
        out_info->has_errors = 1;
        return err;
    }

    /* Verify MBR signature 0x55, 0xAA */
    if (mbr_buf[510] == 0x55 && mbr_buf[511] == 0xAA) {
        out_info->has_valid_mbr_sig = 1;
    } else {
        out_info->has_valid_mbr_sig = 0;
        out_info->scheme = TABLE_SCHEME_RAW;
        snprintf(out_info->status_summary, sizeof(out_info->status_summary),
                 "No valid MBR signature (found 0x%02X%02X)", mbr_buf[511], mbr_buf[510]);
        return STORAGE_OK;
    }

    out_info->scheme = TABLE_SCHEME_MBR;

    /* Parse 4 Partition Table Entries at 0x1BE */
    for (int i = 0; i < MBR_MAX_PARTITIONS; i++) {
        uint32_t off = 0x1BE + (i * 16);
        partition_entry_t* p = &out_info->partitions[i];
        p->index = i;

        uint8_t boot_flag = mbr_buf[off + 0];
        p->type_code     = mbr_buf[off + 4];
        p->type_name     = partition_type_name(p->type_code);

        if (boot_flag == 0x80) {
            p->is_bootable = 1;
        } else if (boot_flag == 0x00) {
            p->is_bootable = 0;
        } else {
            /* Invalid boot indicator flag */
            p->is_bootable = -1;
            out_info->has_errors = 1;
        }

        uint32_t start_lba = (uint32_t)mbr_buf[off + 8]  |
                             ((uint32_t)mbr_buf[off + 9]  << 8) |
                             ((uint32_t)mbr_buf[off + 10] << 16) |
                             ((uint32_t)mbr_buf[off + 11] << 24);

        uint32_t sec_count = (uint32_t)mbr_buf[off + 12] |
                             ((uint32_t)mbr_buf[off + 13] << 8) |
                             ((uint32_t)mbr_buf[off + 14] << 16) |
                             ((uint32_t)mbr_buf[off + 15] << 24);

        p->start_lba    = start_lba;
        p->sector_count = sec_count;
        p->size_bytes   = (uint64_t)sec_count * dev->sector_size;

        if (p->type_code != PART_TYPE_EMPTY && sec_count > 0) {
            p->is_valid = 1;
            p->end_lba  = p->start_lba + p->sector_count - 1;
            out_info->partition_count++;

            /* Bounds check against disk capacity */
            if (p->end_lba >= dev->sector_count) {
                p->out_of_bounds = 1;
                out_info->has_errors = 1;
            }

            /* Check for GPT Protective entry */
            if (p->type_code == PART_TYPE_GPT_PROTECTIVE) {
                out_info->is_gpt_protective = 1;
            }
        }
    }

    /* Check for GPT Protective Header at LBA 1 if protective MBR detected */
    if (out_info->is_gpt_protective) {
        uint8_t gpt_buf[512];
        if (storage_read(dev, 1, 1, gpt_buf) == STORAGE_OK) {
            if (memcmp(gpt_buf, GPT_SIGNATURE_MAGIC, 8) == 0) {
                out_info->is_gpt_valid = 1;
                out_info->scheme = TABLE_SCHEME_GPT;
                snprintf(out_info->status_summary, sizeof(out_info->status_summary),
                         "GPT table detected (read-only inspection; MBR required for 32-bit x86 legacy install)");
                return STORAGE_OK;
            }
        }
    }

    /* Overlap detection across active partitions */
    for (int i = 0; i < MBR_MAX_PARTITIONS; i++) {
        if (!out_info->partitions[i].is_valid) continue;
        for (int j = i + 1; j < MBR_MAX_PARTITIONS; j++) {
            if (!out_info->partitions[j].is_valid) continue;

            uint64_t s1 = out_info->partitions[i].start_lba;
            uint64_t e1 = out_info->partitions[i].end_lba;
            uint64_t s2 = out_info->partitions[j].start_lba;
            uint64_t e2 = out_info->partitions[j].end_lba;

            if (!(e1 < s2 || s1 > e2)) {
                out_info->partitions[i].has_overlap = 1;
                out_info->partitions[j].has_overlap = 1;
                out_info->has_errors = 1;
            }
        }
    }

    if (out_info->has_errors) {
        snprintf(out_info->status_summary, sizeof(out_info->status_summary),
                 "MBR parsed with errors (overlap or bounds violation detected)");
    } else {
        snprintf(out_info->status_summary, sizeof(out_info->status_summary),
                 "MBR valid: %d partition(s) recognized", out_info->partition_count);
    }

    return STORAGE_OK;
}

