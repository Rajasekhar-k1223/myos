#include "fs_probe64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static fs_probe_result_t s_fs_results;

int fs_probe64_init(void) {
    memset(&s_fs_results, 0, sizeof(s_fs_results));
    s_fs_results.best_candidate_index = -1;
    serial64_print("[FS_PROBE] Filesystem Probing Engine Initialized\n");
    return 0;
}

int fs_probe64_probe_partition(block_device_t* dev, const partition64_entry_t* part, fs_candidate_t* out_cand) {
    if (!dev || !part || !out_cand) return -1;
    memset(out_cand, 0, sizeof(*out_cand));
    out_cand->dev = dev;
    out_cand->part = *part;
    out_cand->score = 0;

    /* 1. Validate Partition Boundaries */
    if (part->start_lba >= dev->sector_count ||
        part->end_lba >= dev->sector_count ||
        part->start_lba > part->end_lba ||
        part->sector_count == 0) {
        strncpy(out_cand->status_msg, "Geometry out of disk capacity", sizeof(out_cand->status_msg) - 1);
        return -2;
    }

    /* 2. Read Superblock at offset 1024 bytes */
    uint32_t sec_size = block_device_get_sector_size(dev);
    uint64_t target_lba = part->start_lba + (1024 / sec_size);
    uint32_t read_count = (1024 + sec_size - 1) / sec_size;
    if (read_count < 2) read_count = 2;

    uint8_t sb_buf[2048];
    if (block_device_read(dev, target_lba, read_count, sb_buf) != BLOCK_OK) {
        strncpy(out_cand->status_msg, "Failed to read superblock", sizeof(out_cand->status_msg) - 1);
        return -3;
    }

    uint32_t byte_off = 1024 % sec_size;
    const ext2_superblock_t* sb = (const ext2_superblock_t*)(sb_buf + byte_off);

    /* 3. Validate Magic 0xEF53 */
    if (sb->s_magic != EXT2_SUPER_MAGIC) {
        strncpy(out_cand->status_msg, "Unsupported filesystem (no 0xEF53 magic)", sizeof(out_cand->status_msg) - 1);
        return -4;
    }

    /* 4. Validate Block Size and Geometry */
    if (sb->s_log_block_size > 6) {
        strncpy(out_cand->status_msg, "Invalid block size (> 64 KiB)", sizeof(out_cand->status_msg) - 1);
        return -5;
    }
    uint32_t block_size = 1024 << sb->s_log_block_size;
    if (sb->s_blocks_count == 0 || sb->s_inodes_count == 0 ||
        sb->s_blocks_per_group == 0 || sb->s_inodes_per_group == 0) {
        strncpy(out_cand->status_msg, "Zero count in superblock geometry", sizeof(out_cand->status_msg) - 1);
        return -6;
    }

    /* 5. Validate Group Descriptors Bounds */
    uint32_t bgd_count = (sb->s_blocks_count + sb->s_blocks_per_group - 1) / sb->s_blocks_per_group;
    if (bgd_count == 0 || bgd_count > 65536) {
        strncpy(out_cand->status_msg, "Invalid block group count", sizeof(out_cand->status_msg) - 1);
        return -7;
    }

    /* 6. Validate Inode and Block Counts */
    if (sb->s_free_blocks_count > sb->s_blocks_count ||
        sb->s_free_inodes_count > sb->s_inodes_count) {
        strncpy(out_cand->status_msg, "Free counts exceed total counts", sizeof(out_cand->status_msg) - 1);
        return -8;
    }

    /* 7. Superblock Metadata Extraction */
    out_cand->is_valid_ext2 = true;
    out_cand->block_size = block_size;
    out_cand->inodes_count = sb->s_inodes_count;
    out_cand->blocks_count = sb->s_blocks_count;
    out_cand->free_blocks_count = sb->s_free_blocks_count;
    out_cand->free_inodes_count = sb->s_free_inodes_count;
    memcpy(out_cand->volume_name, sb->s_volume_name, 16);
    out_cand->volume_name[16] = '\0';

    out_cand->score = 50;
    if (part->is_linux_ext) out_cand->score += 20;
    if (dev->type == BLOCK_DEV_NVME || dev->type == BLOCK_DEV_AHCI) out_cand->score += 15;

    /* 8. Stage Mount Read-Only & Verify Known Files */
    int mr = ext2_64_mount(dev, part->start_lba);
    if (mr == 0) {
        if (ext2_64_validate_root()) {
            out_cand->root_hierarchy_verified = true;
            out_cand->score += 100;
            strncpy(out_cand->status_msg, "Valid EXT2 with verified root hierarchy", sizeof(out_cand->status_msg) - 1);
        } else {
            out_cand->root_hierarchy_verified = false;
            strncpy(out_cand->status_msg, "Valid EXT2, unverified root hierarchy", sizeof(out_cand->status_msg) - 1);
        }
        ext2_64_unmount();
    } else {
        strncpy(out_cand->status_msg, "Mount check failed", sizeof(out_cand->status_msg) - 1);
    }

    serial64_print("[FS_PROBE] ");
    serial64_print(dev->name);
    serial64_print(" Part #");
    serial64_print_dec(part->index);
    serial64_print(": EXT2 (BSize=");
    serial64_print_dec(block_size);
    serial64_print(", Inodes=");
    serial64_print_dec(out_cand->inodes_count);
    serial64_print(", RootVerified=");
    serial64_print(out_cand->root_hierarchy_verified ? "YES" : "NO");
    serial64_print(", Score=");
    serial64_print_dec(out_cand->score);
    serial64_print(")\n");

    return 0;
}

int fs_probe64_probe_all(const partition_manager_state_t* part_mgr) {
    if (!part_mgr) return -1;
    s_fs_results.candidate_count = 0;
    s_fs_results.best_candidate_index = -1;
    int max_score = -1;

    for (uint32_t d = 0; d < part_mgr->disk_count; d++) {
        const disk_partition_info_t* disk = &part_mgr->disks[d];
        if (!disk->dev || !disk->dev->is_online) continue;

        for (uint32_t p = 0; p < disk->partition_count && s_fs_results.candidate_count < FS_PROBE_MAX_CANDIDATES; p++) {
            const partition64_entry_t* part = &disk->partitions[p];
            if (!part->is_valid) continue;

            fs_candidate_t cand;
            if (fs_probe64_probe_partition(disk->dev, part, &cand) == 0 && cand.is_valid_ext2) {
                uint32_t idx = s_fs_results.candidate_count++;
                s_fs_results.candidates[idx] = cand;

                if (cand.score > max_score) {
                    max_score = cand.score;
                    s_fs_results.best_candidate_index = (int)idx;
                }
            }
        }
    }
    return s_fs_results.candidate_count;
}

const fs_probe_result_t* fs_probe64_get_results(void) {
    return &s_fs_results;
}

const fs_candidate_t* fs_probe64_get_best_candidate(void) {
    if (s_fs_results.best_candidate_index < 0 ||
        s_fs_results.best_candidate_index >= (int)s_fs_results.candidate_count) {
        return NULL;
    }
    return &s_fs_results.candidates[s_fs_results.best_candidate_index];
}

