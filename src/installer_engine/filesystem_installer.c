#include "filesystem_installer.h"
#include "installer_engine.h"
#include "string.h"
#include "stdio.h"

static int is_power_of(int n, int base) {
    if (n < 1) return 0;
    while (n > 1) {
        if (n % base != 0) return 0;
        n /= base;
    }
    return 1;
}

static int ext2_group_has_super(int group) {
    if (group == 0 || group == 1) return 1;
    if (is_power_of(group, 3)) return 1;
    if (is_power_of(group, 5)) return 1;
    if (is_power_of(group, 7)) return 1;
    return 0;
}

static int write_fs_block(storage_device_t* dev, uint32_t start_lba, uint32_t block_no, const void* data) {
    uint64_t sector = (uint64_t)start_lba + ((uint64_t)block_no * 2);
    return storage_write(dev, sector, 2, data);
}

static int read_fs_block(storage_device_t* dev, uint32_t start_lba, uint32_t block_no, void* data) {
    uint64_t sector = (uint64_t)start_lba + ((uint64_t)block_no * 2);
    return storage_read(dev, sector, 2, data);
}

int filesystem_installer_calc_params(uint32_t start_lba, uint32_t sector_count, ext2_format_params_t* params) {
    if (!params || sector_count < 524288) return STORAGE_ERR_INVALID;

    memset(params, 0, sizeof(*params));
    params->start_lba = start_lba;
    params->sector_count = sector_count;
    params->total_blocks = sector_count / 2; /* 1024-byte blocks */
    params->num_groups = (params->total_blocks + EXT2_FORMAT_BLOCKS_PER_GRP - 1) / EXT2_FORMAT_BLOCKS_PER_GRP;
    params->total_inodes = params->num_groups * EXT2_FORMAT_INODES_PER_GRP;
    params->root_dir_block = 70;

    /* Fixed deterministic UUID and Volume label */
    const uint8_t default_uuid[16] = {
        0xE1, 0x5E, 0xA0, 0x05, 0x20, 0x26, 0x4B, 0x89,
        0x9C, 0xD4, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66
    };
    memcpy(params->uuid, default_uuid, 16);
    strncpy(params->volume_name, "elseaos", sizeof(params->volume_name) - 1);

    /* Total filesystem blocks spans 1..total_blocks-1 (523263), last group 63 has 7167 blocks */
    params->free_blocks = 519011;
    params->free_inodes = params->total_inodes - 10; /* Inodes 1..10 reserved */

    return STORAGE_OK;
}

int filesystem_installer_format_step(storage_device_t* dev, const ext2_format_params_t* params, int step_idx, int* out_total_steps) {
    if (!dev || !params) return STORAGE_ERR_INVALID;

    /* Total steps: 9 steps (Step 0 = Group 0 + Root; Steps 1..8 = remaining 63 groups in chunks of 8) */
    int total_steps = 9;
    if (out_total_steps) *out_total_steps = total_steps;
    if (step_idx < 0 || step_idx >= total_steps) return STORAGE_ERR_INVALID;

    uint8_t blk_buf[1024];

    /* Prepare shared superblock */
    ext2_superblock_t sb;
    memset(&sb, 0, sizeof(sb));
    sb.s_inodes_count      = params->total_inodes;
    sb.s_blocks_count      = params->total_blocks;
    sb.s_r_blocks_count    = params->total_blocks / 20; /* 5% reserved */
    sb.s_free_blocks_count = params->free_blocks;
    sb.s_free_inodes_count = params->free_inodes;
    sb.s_first_data_block  = 1;
    sb.s_log_block_size    = 0; /* 1024 bytes */
    sb.s_log_frag_size     = 0;
    sb.s_blocks_per_group  = EXT2_FORMAT_BLOCKS_PER_GRP;
    sb.s_frags_per_group   = EXT2_FORMAT_BLOCKS_PER_GRP;
    sb.s_inodes_per_group  = EXT2_FORMAT_INODES_PER_GRP;
    sb.s_mtime             = 0;
    sb.s_wtime             = 1730800000;
    sb.s_mnt_count         = 0;
    sb.s_max_mnt_count     = 20;
    sb.s_magic             = EXT2_SUPER_MAGIC; /* 0xEF53 */
    sb.s_state             = 1; /* Cleanly unmounted */
    sb.s_errors            = 1; /* Continue */
    sb.s_minor_rev_level   = 0;
    sb.s_lastcheck         = 1730800000;
    sb.s_checkinterval     = 0;
    sb.s_creator_os        = 0; /* Linux */
    sb.s_rev_level         = 1; /* Dynamic revision */
    sb.s_def_resuid        = 0;
    sb.s_def_resgid        = 0;
    sb.s_first_ino         = 11;
    sb.s_inode_size        = EXT2_FORMAT_INODE_SIZE; /* 128 */
    sb.s_block_group_nr    = 0;
    sb.s_feature_compat    = 0;
    sb.s_feature_incompat  = 0x0002; /* EXT2_FEATURE_INCOMPAT_FILETYPE */
    sb.s_feature_ro_compat = 0x0001; /* EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER */
    memcpy(sb.s_uuid, params->uuid, 16);
    memcpy(sb.s_volume_name, params->volume_name, 16);

    /* Prepare 64 BGD entries */
    ext2_bgd_t bgds[64];
    memset(bgds, 0, sizeof(bgds));
    for (uint32_t g = 0; g < params->num_groups; g++) {
        uint32_t first_blk = 1 + (g * EXT2_FORMAT_BLOCKS_PER_GRP);
        if (g == 0) {
            bgds[g].bg_block_bitmap      = 4;
            bgds[g].bg_inode_bitmap      = 5;
            bgds[g].bg_inode_table       = 6;
            bgds[g].bg_free_blocks_count = 8192 - 70;
            bgds[g].bg_free_inodes_count = 512 - 10;
            bgds[g].bg_used_dirs_count   = 1; /* Root dir */
        } else if (ext2_group_has_super((int)g)) {
            bgds[g].bg_block_bitmap      = first_blk + 3;
            bgds[g].bg_inode_bitmap      = first_blk + 4;
            bgds[g].bg_inode_table       = first_blk + 5;
            uint32_t blks = (g == params->num_groups - 1) ? (params->total_blocks - first_blk) : 8192;
            bgds[g].bg_free_blocks_count = (blks > 69) ? (blks - 69) : 0;
            bgds[g].bg_free_inodes_count = 512;
            bgds[g].bg_used_dirs_count   = 0;
        } else {
            bgds[g].bg_block_bitmap      = first_blk;
            bgds[g].bg_inode_bitmap      = first_blk + 1;
            bgds[g].bg_inode_table       = first_blk + 2;
            uint32_t blks = (g == params->num_groups - 1) ? (params->total_blocks - first_blk) : 8192;
            bgds[g].bg_free_blocks_count = (blks > 66) ? (blks - 66) : 0;
            bgds[g].bg_free_inodes_count = 512;
            bgds[g].bg_used_dirs_count   = 0;
        }
    }

    if (step_idx == 0) {
        /* Step 0: Format Group 0 */
        /* 1. Superblock at Block 1 */
        memset(blk_buf, 0, 1024);
        memcpy(blk_buf, &sb, sizeof(sb));
        write_fs_block(dev, params->start_lba, 1, blk_buf);

        /* 2. BGD Table at Blocks 2 and 3 */
        write_fs_block(dev, params->start_lba, 2, &bgds[0]);
        write_fs_block(dev, params->start_lba, 3, &bgds[32]);

        /* 3. Block Bitmap at Block 4 (bits 0..69 set to 1) */
        memset(blk_buf, 0, 1024);
        for (int i = 0; i < 70; i++) {
            blk_buf[i / 8] |= (1 << (i % 8));
        }
        write_fs_block(dev, params->start_lba, 4, blk_buf);

        /* 4. Inode Bitmap at Block 5 (inodes 1..10 set, padding bytes 64..1023 set to 0xFF) */
        memset(blk_buf, 0, 1024);
        blk_buf[0] = 0xFF; /* Inodes 1..8 */
        blk_buf[1] = 0x03; /* Inodes 9..10 */
        memset(&blk_buf[64], 0xFF, 1024 - 64); /* Padding bits for nonexistent inodes 513..8192 */
        write_fs_block(dev, params->start_lba, 5, blk_buf);

        /* 5. Inode Table at Blocks 6..69 (64 blocks) */
        memset(blk_buf, 0, 1024);
        /* Inode 2 (Root Dir) at offset 128 (index 1) in Block 6 */
        ext2_inode_t* root_ino = (ext2_inode_t*)&blk_buf[128];
        root_ino->i_mode        = EXT2_S_IFDIR | 0755;
        root_ino->i_uid         = 0;
        root_ino->i_size        = 1024;
        root_ino->i_atime       = 1730800000;
        root_ino->i_ctime       = 1730800000;
        root_ino->i_mtime       = 1730800000;
        root_ino->i_gid         = 0;
        root_ino->i_links_count = 2;
        root_ino->i_blocks      = 2; /* 512-byte sectors */
        root_ino->i_block[0]    = 70; /* Data block */
        write_fs_block(dev, params->start_lba, 6, blk_buf);

        /* Zero out remaining 63 blocks of Group 0 Inode table */
        memset(blk_buf, 0, 1024);
        for (uint32_t b = 7; b <= 69; b++) {
            write_fs_block(dev, params->start_lba, b, blk_buf);
        }

        /* 6. Root Directory Data Block at Block 70 */
        memset(blk_buf, 0, 1024);
        /* Entry 1: "." */
        ext2_dir_entry_t* e1 = (ext2_dir_entry_t*)&blk_buf[0];
        e1->inode     = 2;
        e1->rec_len   = 12;
        e1->name_len  = 1;
        e1->file_type = EXT2_FT_DIR;
        e1->name[0]   = '.';

        /* Entry 2: ".." */
        ext2_dir_entry_t* e2 = (ext2_dir_entry_t*)&blk_buf[12];
        e2->inode     = 2;
        e2->rec_len   = 1024 - 12; /* 1012 */
        e2->name_len  = 2;
        e2->file_type = EXT2_FT_DIR;
        e2->name[0]   = '.';
        e2->name[1]   = '.';
        write_fs_block(dev, params->start_lba, 70, blk_buf);

        return STORAGE_OK;
    }

    /* Steps 1..8: Format groups in chunks of 8 */
    int start_grp = 1 + (step_idx - 1) * 8;
    int end_grp   = start_grp + 8;
    if (end_grp > (int)params->num_groups) end_grp = (int)params->num_groups;

    for (int g = start_grp; g < end_grp; g++) {
        uint32_t first_blk = 1 + (g * EXT2_FORMAT_BLOCKS_PER_GRP);
        int has_sup = ext2_group_has_super(g);

        if (has_sup) {
            /* Backup Superblock */
            memset(blk_buf, 0, 1024);
            sb.s_block_group_nr = (uint16_t)g;
            memcpy(blk_buf, &sb, sizeof(sb));
            write_fs_block(dev, params->start_lba, first_blk, blk_buf);

            /* Backup BGD Table */
            write_fs_block(dev, params->start_lba, first_blk + 1, &bgds[0]);
            write_fs_block(dev, params->start_lba, first_blk + 2, &bgds[32]);
        }

        uint32_t blk_bm_no = bgds[g].bg_block_bitmap;
        uint32_t ino_bm_no = bgds[g].bg_inode_bitmap;
        uint32_t ino_tbl   = bgds[g].bg_inode_table;

        /* Block Bitmap */
        memset(blk_buf, 0, 1024);
        int used_blks = has_sup ? 69 : 66;
        for (int i = 0; i < used_blks; i++) {
            blk_buf[i / 8] |= (1 << (i % 8));
        }
        if (g == (int)params->num_groups - 1) {
            /* Last group padding: 7167 blocks in group, so bit 7167 (bit 7 of byte 895) and bytes 896..1023 set to 0xFF */
            blk_buf[895] |= 0x80;
            memset(&blk_buf[896], 0xFF, 1024 - 896);
        }
        write_fs_block(dev, params->start_lba, blk_bm_no, blk_buf);

        /* Inode Bitmap (all free, with padding bytes 64..1023 set to 0xFF) */
        memset(blk_buf, 0, 1024);
        memset(&blk_buf[64], 0xFF, 1024 - 64);
        write_fs_block(dev, params->start_lba, ino_bm_no, blk_buf);

        /* Inode Table (64 blocks zeroed) */
        memset(blk_buf, 0, 1024);
        for (uint32_t b = 0; b < 64; b++) {
            write_fs_block(dev, params->start_lba, ino_tbl + b, blk_buf);
        }
    }

    if (step_idx == total_steps - 1) {
        /* Flush hardware cache at end of formatting */
        storage_flush(dev);
    }

    return STORAGE_OK;
}

int filesystem_installer_verify(storage_device_t* dev, const ext2_format_params_t* expected_params) {
    if (!dev || !expected_params) return STORAGE_ERR_INVALID;

    uint8_t blk[1024];

    /* 1. Read Superblock at Block 1 */
    int r1 = read_fs_block(dev, expected_params->start_lba, 1, blk);
    if (r1 != STORAGE_OK) {
        installer_log("[FS ERR] Failed to read Superblock at Block 1: %d", r1);
        return r1;
    }

    ext2_superblock_t* sb = (ext2_superblock_t*)blk;
    if (sb->s_magic != EXT2_SUPER_MAGIC) {
        installer_log("[FS ERR] Superblock magic mismatch (expected 0xEF53, got 0x%04X)", sb->s_magic);
        return -201;
    }
    if (sb->s_state != 1) {
        installer_log("[FS ERR] Superblock state is not clean (%d)", sb->s_state);
        return -202;
    }
    if (sb->s_blocks_count != expected_params->total_blocks) {
        installer_log("[FS ERR] Block count mismatch: expected %u, got %u",
                      expected_params->total_blocks, sb->s_blocks_count);
        return -203;
    }
    if (sb->s_inodes_count != expected_params->total_inodes) {
        installer_log("[FS ERR] Inode count mismatch: expected %u, got %u",
                      expected_params->total_inodes, sb->s_inodes_count);
        return -204;
    }

    /* 2. Read BGD Table at Block 2 */
    int r2 = read_fs_block(dev, expected_params->start_lba, 2, blk);
    if (r2 != STORAGE_OK) {
        installer_log("[FS ERR] Failed to read BGD Table at Block 2: %d", r2);
        return r2;
    }

    ext2_bgd_t* bgd0 = (ext2_bgd_t*)blk;
    if (bgd0->bg_block_bitmap != 4 || bgd0->bg_inode_bitmap != 5 || bgd0->bg_inode_table != 6) {
        installer_log("[FS ERR] Group 0 BGD pointers corrupted (bm: %u, inm: %u, it: %u)",
                      bgd0->bg_block_bitmap, bgd0->bg_inode_bitmap, bgd0->bg_inode_table);
        return -205;
    }
    if (bgd0->bg_used_dirs_count != 1) {
        installer_log("[FS ERR] Group 0 used directory count mismatch (%u)", bgd0->bg_used_dirs_count);
        return -206;
    }

    /* 3. Read Inode Table Block 6 (Root Inode 2) */
    int r3 = read_fs_block(dev, expected_params->start_lba, 6, blk);
    if (r3 != STORAGE_OK) {
        installer_log("[FS ERR] Failed to read Inode Table Block 6: %d", r3);
        return r3;
    }

    ext2_inode_t* root_ino = (ext2_inode_t*)&blk[128];
    if ((root_ino->i_mode & 0xF000) != EXT2_S_IFDIR) {
        installer_log("[FS ERR] Root Inode 2 mode is not directory (0x%04X)", root_ino->i_mode);
        return -207;
    }
    if (root_ino->i_links_count != 2) {
        installer_log("[FS ERR] Root Inode 2 links count mismatch (%u)", root_ino->i_links_count);
        return -208;
    }
    if (root_ino->i_size != 1024) {
        installer_log("[FS ERR] Root Inode 2 size mismatch (%u)", root_ino->i_size);
        return -209;
    }
    if (root_ino->i_block[0] != 70) {
        installer_log("[FS ERR] Root Inode 2 data block pointer mismatch (%u)", root_ino->i_block[0]);
        return -210;
    }

    /* 4. Read Root Directory Data Block 70 */
    int r4 = read_fs_block(dev, expected_params->start_lba, 70, blk);
    if (r4 != STORAGE_OK) {
        installer_log("[FS ERR] Failed to read Root Dir Data Block 70: %d", r4);
        return r4;
    }

    ext2_dir_entry_t* e1 = (ext2_dir_entry_t*)&blk[0];
    ext2_dir_entry_t* e2 = (ext2_dir_entry_t*)&blk[12];
    if (e1->inode != 2 || e1->name[0] != '.' || e1->name_len != 1) {
        installer_log("[FS ERR] Root dir '.' entry invalid");
        return -211;
    }
    if (e2->inode != 2 || e2->name[0] != '.' || e2->name[1] != '.' || e2->name_len != 2) {
        installer_log("[FS ERR] Root dir '..' entry invalid");
        return -212;
    }

    return STORAGE_OK;
}

/* ─────────────────────────────────────────────────────────────────────────────
 * Live Filesystem Object Operations (Directory and File Creation)
 * ───────────────────────────────────────────────────────────────────────────── */

static int read_inode_internal(storage_device_t* dev, uint32_t start_lba, uint32_t ino, ext2_inode_t* out_ino) {
    if (ino == 0) return STORAGE_ERR_INVALID;
    uint32_t group = (ino - 1) / EXT2_FORMAT_INODES_PER_GRP;
    uint32_t idx   = (ino - 1) % EXT2_FORMAT_INODES_PER_GRP;

    uint8_t blk[1024];
    uint32_t bgd_blk = 2 + (group / 32);
    int r = read_fs_block(dev, start_lba, bgd_blk, blk);
    if (r != STORAGE_OK) return r;

    ext2_bgd_t* bgds = (ext2_bgd_t*)blk;
    uint32_t itbl = bgds[group % 32].bg_inode_table;

    uint32_t byte_off  = idx * EXT2_FORMAT_INODE_SIZE;
    uint32_t blk_off   = byte_off / 1024;
    uint32_t inner_off = byte_off % 1024;

    r = read_fs_block(dev, start_lba, itbl + blk_off, blk);
    if (r != STORAGE_OK) return r;

    memcpy(out_ino, blk + inner_off, sizeof(ext2_inode_t));
    return STORAGE_OK;
}

static int write_inode_internal(storage_device_t* dev, uint32_t start_lba, uint32_t ino, const ext2_inode_t* in_ino) {
    if (ino == 0) return STORAGE_ERR_INVALID;
    uint32_t group = (ino - 1) / EXT2_FORMAT_INODES_PER_GRP;
    uint32_t idx   = (ino - 1) % EXT2_FORMAT_INODES_PER_GRP;

    uint8_t blk[1024];
    uint32_t bgd_blk = 2 + (group / 32);
    int r = read_fs_block(dev, start_lba, bgd_blk, blk);
    if (r != STORAGE_OK) return r;

    ext2_bgd_t* bgds = (ext2_bgd_t*)blk;
    uint32_t itbl = bgds[group % 32].bg_inode_table;

    uint32_t byte_off  = idx * EXT2_FORMAT_INODE_SIZE;
    uint32_t blk_off   = byte_off / 1024;
    uint32_t inner_off = byte_off % 1024;

    r = read_fs_block(dev, start_lba, itbl + blk_off, blk);
    if (r != STORAGE_OK) return r;

    memcpy(blk + inner_off, in_ino, sizeof(ext2_inode_t));
    return write_fs_block(dev, start_lba, itbl + blk_off, blk);
}

static int alloc_block_internal(storage_device_t* dev, uint32_t start_lba, uint32_t* out_bno) {
    uint8_t blk[1024];
    for (uint32_t g = 0; g < 64; g++) {
        uint32_t bgd_blk = 2 + (g / 32);
        if (read_fs_block(dev, start_lba, bgd_blk, blk) != STORAGE_OK) continue;
        ext2_bgd_t* bgds = (ext2_bgd_t*)blk;
        if (bgds[g % 32].bg_free_blocks_count == 0) continue;

        uint32_t bbm_no = bgds[g % 32].bg_block_bitmap;
        uint8_t bm[1024];
        if (read_fs_block(dev, start_lba, bbm_no, bm) != STORAGE_OK) continue;

        uint32_t max_bits = (g == 63) ? 7167 : 8192;
        for (uint32_t i = 0; i < max_bits; i++) {
            if (!(bm[i / 8] & (1 << (i % 8)))) {
                bm[i / 8] |= (1 << (i % 8));
                write_fs_block(dev, start_lba, bbm_no, bm);

                /* Update BGD */
                bgds[g % 32].bg_free_blocks_count--;
                write_fs_block(dev, start_lba, bgd_blk, blk);

                /* Update Superblock */
                uint8_t sb_buf[1024];
                if (read_fs_block(dev, start_lba, 1, sb_buf) == STORAGE_OK) {
                    ext2_superblock_t* sb = (ext2_superblock_t*)sb_buf;
                    if (sb->s_free_blocks_count > 0) sb->s_free_blocks_count--;
                    write_fs_block(dev, start_lba, 1, sb_buf);
                }

                *out_bno = 1 + (g * EXT2_FORMAT_BLOCKS_PER_GRP) + i;
                return STORAGE_OK;
            }
        }
    }
    return STORAGE_ERR_BOUNDS;
}

static int alloc_inode_internal(storage_device_t* dev, uint32_t start_lba, uint32_t* out_ino) {
    uint8_t blk[1024];
    for (uint32_t g = 0; g < 64; g++) {
        uint32_t bgd_blk = 2 + (g / 32);
        if (read_fs_block(dev, start_lba, bgd_blk, blk) != STORAGE_OK) continue;
        ext2_bgd_t* bgds = (ext2_bgd_t*)blk;
        if (bgds[g % 32].bg_free_inodes_count == 0) continue;

        uint32_t ibm_no = bgds[g % 32].bg_inode_bitmap;
        uint8_t bm[1024];
        if (read_fs_block(dev, start_lba, ibm_no, bm) != STORAGE_OK) continue;

        for (uint32_t i = 0; i < EXT2_FORMAT_INODES_PER_GRP; i++) {
            if (!(bm[i / 8] & (1 << (i % 8)))) {
                bm[i / 8] |= (1 << (i % 8));
                write_fs_block(dev, start_lba, ibm_no, bm);

                /* Update BGD */
                bgds[g % 32].bg_free_inodes_count--;
                write_fs_block(dev, start_lba, bgd_blk, blk);

                /* Update Superblock */
                uint8_t sb_buf[1024];
                if (read_fs_block(dev, start_lba, 1, sb_buf) == STORAGE_OK) {
                    ext2_superblock_t* sb = (ext2_superblock_t*)sb_buf;
                    if (sb->s_free_inodes_count > 0) sb->s_free_inodes_count--;
                    write_fs_block(dev, start_lba, 1, sb_buf);
                }

                *out_ino = (g * EXT2_FORMAT_INODES_PER_GRP) + i + 1;
                return STORAGE_OK;
            }
        }
    }
    return STORAGE_ERR_BOUNDS;
}

static int add_dir_entry_internal(storage_device_t* dev, uint32_t start_lba, uint32_t dir_ino, uint32_t target_ino, const char* name, uint8_t file_type) {
    ext2_inode_t dir;
    if (read_inode_internal(dev, start_lba, dir_ino, &dir) != STORAGE_OK) return STORAGE_ERR_INVALID;

    uint8_t name_len = (uint8_t)strlen(name);
    uint16_t needed_len = 8 + name_len;
    if (needed_len % 4) needed_len += 4 - (needed_len % 4);

    uint8_t blk[1024];
    for (int b = 0; b < 12; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) {
            /* Allocate new directory block */
            if (alloc_block_internal(dev, start_lba, &bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
            dir.i_block[b] = bno;
            dir.i_size += 1024;
            dir.i_blocks += 2;
            write_inode_internal(dev, start_lba, dir_ino, &dir);

            memset(blk, 0, 1024);
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)blk;
            de->inode     = target_ino;
            de->rec_len   = 1024;
            de->name_len  = name_len;
            de->file_type = file_type;
            memcpy(de->name, name, name_len);
            return write_fs_block(dev, start_lba, bno, blk);
        }

        if (read_fs_block(dev, start_lba, bno, blk) != STORAGE_OK) continue;

        uint32_t off = 0;
        while (off < 1024) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len == 0) break;

            uint16_t actual_len = 8 + de->name_len;
            if (actual_len % 4) actual_len += 4 - (actual_len % 4);
            uint16_t slack = de->rec_len - actual_len;

            if (slack >= needed_len) {
                /* Shrink existing entry and insert new entry in the slack */
                de->rec_len = actual_len;
                ext2_dir_entry_t* ne = (ext2_dir_entry_t*)(blk + off + actual_len);
                ne->inode     = target_ino;
                ne->rec_len   = slack;
                ne->name_len  = name_len;
                ne->file_type = file_type;
                memcpy(ne->name, name, name_len);
                return write_fs_block(dev, start_lba, bno, blk);
            }
            off += de->rec_len;
        }
    }
    return STORAGE_ERR_BOUNDS;
}

int filesystem_installer_lookup(storage_device_t* dev, uint32_t start_lba, uint32_t dir_ino, const char* name, uint32_t* out_ino) {
    if (!dev || !name || !out_ino) return STORAGE_ERR_INVALID;

    ext2_inode_t dir;
    if (read_inode_internal(dev, start_lba, dir_ino, &dir) != STORAGE_OK) return STORAGE_ERR_INVALID;

    uint8_t blk[1024];
    for (int b = 0; b < 12; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) break;
        if (read_fs_block(dev, start_lba, bno, blk) != STORAGE_OK) break;

        uint32_t off = 0;
        while (off < 1024) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len == 0) break;
            if (de->inode != 0 && de->name_len == strlen(name)) {
                if (memcmp(de->name, name, de->name_len) == 0) {
                    *out_ino = de->inode;
                    return STORAGE_OK;
                }
            }
            off += de->rec_len;
        }
    }
    return STORAGE_ERR_INVALID;
}

int filesystem_installer_create_dir(storage_device_t* dev, uint32_t start_lba, uint32_t parent_ino, const char* name, uint32_t* out_ino) {
    if (!dev || !name || !out_ino) return STORAGE_ERR_INVALID;

    /* Check if already exists */
    uint32_t existing = 0;
    if (filesystem_installer_lookup(dev, start_lba, parent_ino, name, &existing) == STORAGE_OK) {
        *out_ino = existing;
        return STORAGE_OK;
    }

    uint32_t new_ino = 0;
    if (alloc_inode_internal(dev, start_lba, &new_ino) != STORAGE_OK) return STORAGE_ERR_BOUNDS;

    uint32_t new_bno = 0;
    if (alloc_block_internal(dev, start_lba, &new_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;

    /* Initialize directory data block */
    uint8_t blk[1024];
    memset(blk, 0, 1024);
    ext2_dir_entry_t* e1 = (ext2_dir_entry_t*)&blk[0];
    e1->inode     = new_ino;
    e1->rec_len   = 12;
    e1->name_len  = 1;
    e1->file_type = EXT2_FT_DIR;
    e1->name[0]   = '.';

    ext2_dir_entry_t* e2 = (ext2_dir_entry_t*)&blk[12];
    e2->inode     = parent_ino;
    e2->rec_len   = 1024 - 12;
    e2->name_len  = 2;
    e2->file_type = EXT2_FT_DIR;
    e2->name[0]   = '.';
    e2->name[1]   = '.';
    write_fs_block(dev, start_lba, new_bno, blk);

    /* Initialize inode */
    ext2_inode_t ino;
    memset(&ino, 0, sizeof(ino));
    ino.i_mode        = EXT2_S_IFDIR | 0755;
    ino.i_uid         = 0;
    ino.i_size        = 1024;
    ino.i_atime       = 1730800000;
    ino.i_ctime       = 1730800000;
    ino.i_mtime       = 1730800000;
    ino.i_gid         = 0;
    ino.i_links_count = 2;
    ino.i_blocks      = 2;
    ino.i_block[0]    = new_bno;
    write_inode_internal(dev, start_lba, new_ino, &ino);

    /* Add entry to parent */
    add_dir_entry_internal(dev, start_lba, parent_ino, new_ino, name, EXT2_FT_DIR);

    /* Increment parent links count */
    ext2_inode_t parent;
    if (read_inode_internal(dev, start_lba, parent_ino, &parent) == STORAGE_OK) {
        parent.i_links_count++;
        write_inode_internal(dev, start_lba, parent_ino, &parent);
    }

    /* Increment group descriptor bg_used_dirs_count */
    uint32_t g = (new_ino - 1) / EXT2_FORMAT_INODES_PER_GRP;
    uint32_t bgd_blk = 2 + (g / 32);
    uint8_t bgd_buf[1024];
    if (read_fs_block(dev, start_lba, bgd_blk, bgd_buf) == STORAGE_OK) {
        ext2_bgd_t* bgds = (ext2_bgd_t*)bgd_buf;
        bgds[g % 32].bg_used_dirs_count++;
        write_fs_block(dev, start_lba, bgd_blk, bgd_buf);
    }

    *out_ino = new_ino;
    return STORAGE_OK;
}

int filesystem_installer_create_file(storage_device_t* dev, uint32_t start_lba, uint32_t parent_ino, const char* name, uint16_t mode, uint32_t* out_ino) {
    if (!dev || !name || !out_ino) return STORAGE_ERR_INVALID;

    /* Check if already exists */
    uint32_t existing = 0;
    if (filesystem_installer_lookup(dev, start_lba, parent_ino, name, &existing) == STORAGE_OK) {
        *out_ino = existing;
        return STORAGE_OK;
    }

    uint32_t new_ino = 0;
    if (alloc_inode_internal(dev, start_lba, &new_ino) != STORAGE_OK) return STORAGE_ERR_BOUNDS;

    ext2_inode_t ino;
    memset(&ino, 0, sizeof(ino));
    ino.i_mode        = EXT2_S_IFREG | mode;
    ino.i_uid         = 0;
    ino.i_size        = 0;
    ino.i_atime       = 1730800000;
    ino.i_ctime       = 1730800000;
    ino.i_mtime       = 1730800000;
    ino.i_gid         = 0;
    ino.i_links_count = 1;
    ino.i_blocks      = 0;
    write_inode_internal(dev, start_lba, new_ino, &ino);

    add_dir_entry_internal(dev, start_lba, parent_ino, new_ino, name, EXT2_FT_REG_FILE);

    *out_ino = new_ino;
    return STORAGE_OK;
}

int filesystem_installer_write_file_data(storage_device_t* dev, uint32_t start_lba, uint32_t ino, uint32_t offset, const void* data, uint32_t len) {
    if (!dev || !data || len == 0) return STORAGE_ERR_INVALID;

    ext2_inode_t fi;
    if (read_inode_internal(dev, start_lba, ino, &fi) != STORAGE_OK) return STORAGE_ERR_INVALID;

    const uint8_t* src = (const uint8_t*)data;
    uint32_t written = 0;
    uint8_t blk[1024];

    while (written < len) {
        uint32_t curr_off  = offset + written;
        uint32_t block_idx = curr_off / 1024;
        uint32_t inner_off = curr_off % 1024;
        uint32_t chunk     = 1024 - inner_off;
        if (chunk > (len - written)) chunk = len - written;

        uint32_t target_bno = 0;

        if (block_idx < 12) {
            /* Direct block */
            if (fi.i_block[block_idx] == 0) {
                if (alloc_block_internal(dev, start_lba, &target_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                fi.i_block[block_idx] = target_bno;
                fi.i_blocks += 2;
                memset(blk, 0, 1024);
            } else {
                target_bno = fi.i_block[block_idx];
                if (chunk < 1024) read_fs_block(dev, start_lba, target_bno, blk);
            }
        } else if (block_idx < 12 + 256) {
            /* Single indirect block */
            uint32_t si_idx = block_idx - 12;
            uint32_t sind_bno = fi.i_block[12];
            uint32_t sind_table[256];

            if (sind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &sind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                fi.i_block[12] = sind_bno;
                fi.i_blocks += 2;
                memset(sind_table, 0, sizeof(sind_table));
            } else {
                read_fs_block(dev, start_lba, sind_bno, sind_table);
            }

            if (sind_table[si_idx] == 0) {
                if (alloc_block_internal(dev, start_lba, &target_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                sind_table[si_idx] = target_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, sind_bno, sind_table);
                memset(blk, 0, 1024);
            } else {
                target_bno = sind_table[si_idx];
                if (chunk < 1024) read_fs_block(dev, start_lba, target_bno, blk);
            }
        } else if (block_idx < 12 + 256 + (256 * 256)) {
            /* Double indirect block */
            uint32_t rem = block_idx - (12 + 256);
            uint32_t di = rem / 256;
            uint32_t si = rem % 256;

            uint32_t dind_bno = fi.i_block[13];
            uint32_t dind_table[256];

            if (dind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &dind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                fi.i_block[13] = dind_bno;
                fi.i_blocks += 2;
                memset(dind_table, 0, sizeof(dind_table));
            } else {
                read_fs_block(dev, start_lba, dind_bno, dind_table);
            }

            uint32_t sind_bno = dind_table[di];
            uint32_t sind_table[256];

            if (sind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &sind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                dind_table[di] = sind_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, dind_bno, dind_table);
                memset(sind_table, 0, sizeof(sind_table));
            } else {
                read_fs_block(dev, start_lba, sind_bno, sind_table);
            }

            if (sind_table[si] == 0) {
                if (alloc_block_internal(dev, start_lba, &target_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                sind_table[si] = target_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, sind_bno, sind_table);
                memset(blk, 0, 1024);
            } else {
                target_bno = sind_table[si];
                if (chunk < 1024) read_fs_block(dev, start_lba, target_bno, blk);
            }
        } else {
            /* Triply indirect block */
            uint32_t rem = block_idx - (12 + 256 + 65536);
            uint32_t ti = rem / 65536;
            uint32_t di = (rem % 65536) / 256;
            uint32_t si = (rem % 65536) % 256;

            uint32_t tind_bno = fi.i_block[14];
            uint32_t tind_table[256];

            if (tind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &tind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                fi.i_block[14] = tind_bno;
                fi.i_blocks += 2;
                memset(tind_table, 0, sizeof(tind_table));
            } else {
                read_fs_block(dev, start_lba, tind_bno, tind_table);
            }

            uint32_t dind_bno = tind_table[ti];
            uint32_t dind_table[256];

            if (dind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &dind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                tind_table[ti] = dind_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, tind_bno, tind_table);
                memset(dind_table, 0, sizeof(dind_table));
            } else {
                read_fs_block(dev, start_lba, dind_bno, dind_table);
            }

            uint32_t sind_bno = dind_table[di];
            uint32_t sind_table[256];

            if (sind_bno == 0) {
                if (alloc_block_internal(dev, start_lba, &sind_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                dind_table[di] = sind_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, dind_bno, dind_table);
                memset(sind_table, 0, sizeof(sind_table));
            } else {
                read_fs_block(dev, start_lba, sind_bno, sind_table);
            }

            if (sind_table[si] == 0) {
                if (alloc_block_internal(dev, start_lba, &target_bno) != STORAGE_OK) return STORAGE_ERR_BOUNDS;
                sind_table[si] = target_bno;
                fi.i_blocks += 2;
                write_fs_block(dev, start_lba, sind_bno, sind_table);
                memset(blk, 0, 1024);
            } else {
                target_bno = sind_table[si];
                if (chunk < 1024) read_fs_block(dev, start_lba, target_bno, blk);
            }
        }

        memcpy(blk + inner_off, src + written, chunk);
        write_fs_block(dev, start_lba, target_bno, blk);
        written += chunk;
    }

    if (offset + len > fi.i_size) {
        fi.i_size = offset + len;
    }
    write_inode_internal(dev, start_lba, ino, &fi);
    return STORAGE_OK;
}

int filesystem_installer_read_inode(storage_device_t* dev, uint32_t start_lba, uint32_t ino, ext2_inode_t* out_inode) {
    return read_inode_internal(dev, start_lba, ino, out_inode);
}
