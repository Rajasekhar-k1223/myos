#include "ext2.h"
#include "ahci.h"
#include "kernel.h"
#include "kheap.h"
#include "string.h"
#include "elf.h"
#include "storage/storage.h"
#include "storage/partition_table.h"

static storage_device_t* s_ext2_dev        = NULL;
static uint32_t          s_ext2_start_lba  = 0;
static ext2_superblock_t* sb               = NULL;
static ext2_bgd_t*        bgd_table        = NULL;
static uint32_t           block_size       = 1024;
static uint32_t           bgd_count        = 0;
static int                mounted          = 0;

/* ── Sector & Block I/O ─────────────────────────────────────────────────── */

static int ext2_read_lba(uint32_t lba, uint32_t count, void* buf) {
    if (s_ext2_dev) {
        return storage_read(s_ext2_dev, s_ext2_start_lba + lba, count, buf) == STORAGE_OK ? 1 : 0;
    }
    return ahci_read(lba, count, buf);
}

static int ext2_write_lba(uint32_t lba, uint32_t count, const void* buf) {
    if (s_ext2_dev) {
        return storage_write(s_ext2_dev, s_ext2_start_lba + lba, count, buf) == STORAGE_OK ? 1 : 0;
    }
    return ahci_write(lba, count, (void*)buf);
}

static int ext2_read_block(uint32_t block_no, void* buf) {
    uint32_t sects = block_size / 512;
    if (sects == 0) sects = 2;
    return ext2_read_lba(block_no * sects, sects, buf);
}

static int ext2_write_block(uint32_t block_no, const void* buf) {
    uint32_t sects = block_size / 512;
    if (sects == 0) sects = 2;
    return ext2_write_lba(block_no * sects, sects, buf);
}

/* ── Inode Operations ───────────────────────────────────────────────────── */

static int ext2_read_inode(uint32_t ino, ext2_inode_t* out) {
    if (!mounted || !sb || !bgd_table || ino == 0 || ino > sb->s_inodes_count) return 0;
    uint32_t group = (ino - 1) / sb->s_inodes_per_group;
    uint32_t index = (ino - 1) % sb->s_inodes_per_group;
    if (group >= bgd_count) return 0;

    uint32_t inode_size = (sb->s_rev_level >= 1 && sb->s_inode_size > 0) ? sb->s_inode_size : 128;
    uint32_t table_block = bgd_table[group].bg_inode_table;
    uint32_t block_off   = (index * inode_size) / block_size;
    uint32_t inner_off   = (index * inode_size) % block_size;

    uint8_t* tmp = (uint8_t*)kmalloc(block_size);
    if (!tmp) return 0;
    if (!ext2_read_block(table_block + block_off, tmp)) {
        kfree(tmp);
        return 0;
    }
    memcpy(out, tmp + inner_off, sizeof(ext2_inode_t));
    kfree(tmp);
    return 1;
}

static int ext2_write_inode(uint32_t ino, const ext2_inode_t* in) {
    if (!mounted || !sb || !bgd_table || ino == 0 || ino > sb->s_inodes_count) return 0;
    uint32_t group = (ino - 1) / sb->s_inodes_per_group;
    uint32_t index = (ino - 1) % sb->s_inodes_per_group;
    if (group >= bgd_count) return 0;

    uint32_t inode_size = (sb->s_rev_level >= 1 && sb->s_inode_size > 0) ? sb->s_inode_size : 128;
    uint32_t table_block = bgd_table[group].bg_inode_table;
    uint32_t block_off   = (index * inode_size) / block_size;
    uint32_t inner_off   = (index * inode_size) % block_size;

    uint8_t* tmp = (uint8_t*)kmalloc(block_size);
    if (!tmp) return 0;
    if (!ext2_read_block(table_block + block_off, tmp)) {
        kfree(tmp);
        return 0;
    }
    memcpy(tmp + inner_off, in, sizeof(ext2_inode_t));
    int ok = ext2_write_block(table_block + block_off, tmp);
    kfree(tmp);
    return ok;
}

/* ── Block & Inode Allocation ───────────────────────────────────────────── */

static uint32_t ext2_alloc_block(void) {
    if (!mounted || !sb || !bgd_table) return 0;
    uint8_t* bitmap = (uint8_t*)kmalloc(block_size);
    if (!bitmap) return 0;

    for (uint32_t g = 0; g < bgd_count; g++) {
        if (bgd_table[g].bg_free_blocks_count == 0) continue;
        if (!ext2_read_block(bgd_table[g].bg_block_bitmap, bitmap)) continue;

        for (uint32_t byte_i = 0; byte_i < block_size; byte_i++) {
            if (bitmap[byte_i] == 0xFF) continue;
            for (int bit = 0; bit < 8; bit++) {
                if (!(bitmap[byte_i] & (1 << bit))) {
                    bitmap[byte_i] |= (1 << bit);
                    ext2_write_block(bgd_table[g].bg_block_bitmap, bitmap);
                    bgd_table[g].bg_free_blocks_count--;
                    if (sb->s_free_blocks_count > 0) sb->s_free_blocks_count--;
                    kfree(bitmap);
                    uint32_t bno = (g * sb->s_blocks_per_group) + (byte_i * 8) + bit + 1;
                    return bno;
                }
            }
        }
    }
    kfree(bitmap);
    return 0;
}

static void ext2_free_block(uint32_t bno) {
    if (!mounted || !sb || !bgd_table || bno == 0) return;
    uint32_t g = (bno - 1) / sb->s_blocks_per_group;
    uint32_t idx = (bno - 1) % sb->s_blocks_per_group;
    if (g >= bgd_count) return;

    uint8_t* bitmap = (uint8_t*)kmalloc(block_size);
    if (!bitmap) return;
    if (ext2_read_block(bgd_table[g].bg_block_bitmap, bitmap)) {
        bitmap[idx / 8] &= ~(1 << (idx % 8));
        ext2_write_block(bgd_table[g].bg_block_bitmap, bitmap);
        bgd_table[g].bg_free_blocks_count++;
        sb->s_free_blocks_count++;
    }
    kfree(bitmap);
}

static uint32_t ext2_alloc_inode(void) {
    if (!mounted || !sb || !bgd_table) return 0;
    uint8_t* bitmap = (uint8_t*)kmalloc(block_size);
    if (!bitmap) return 0;

    for (uint32_t g = 0; g < bgd_count; g++) {
        if (bgd_table[g].bg_free_inodes_count == 0) continue;
        if (!ext2_read_block(bgd_table[g].bg_inode_bitmap, bitmap)) continue;

        for (uint32_t byte_i = 0; byte_i < block_size; byte_i++) {
            if (bitmap[byte_i] == 0xFF) continue;
            for (int bit = 0; bit < 8; bit++) {
                if (!(bitmap[byte_i] & (1 << bit))) {
                    bitmap[byte_i] |= (1 << bit);
                    ext2_write_block(bgd_table[g].bg_inode_bitmap, bitmap);
                    bgd_table[g].bg_free_inodes_count--;
                    if (sb->s_free_inodes_count > 0) sb->s_free_inodes_count--;
                    kfree(bitmap);
                    uint32_t ino = (g * sb->s_inodes_per_group) + (byte_i * 8) + bit + 1;
                    return ino;
                }
            }
        }
    }
    kfree(bitmap);
    return 0;
}

static void ext2_free_inode(uint32_t ino) {
    if (!mounted || !sb || !bgd_table || ino == 0) return;
    uint32_t g = (ino - 1) / sb->s_inodes_per_group;
    uint32_t idx = (ino - 1) % sb->s_inodes_per_group;
    if (g >= bgd_count) return;

    uint8_t* bitmap = (uint8_t*)kmalloc(block_size);
    if (!bitmap) return;
    if (ext2_read_block(bgd_table[g].bg_inode_bitmap, bitmap)) {
        bitmap[idx / 8] &= ~(1 << (idx % 8));
        ext2_write_block(bgd_table[g].bg_inode_bitmap, bitmap);
        bgd_table[g].bg_free_inodes_count++;
        sb->s_free_inodes_count++;
    }
    kfree(bitmap);
}

static int ext2_is_power_of(int val, int base) {
    if (val <= 0) return 0;
    while (val > 1) {
        if (val % base != 0) return 0;
        val /= base;
    }
    return 1;
}

static int ext2_group_has_super(int group) {
    if (group == 0 || group == 1) return 1;
    if (ext2_is_power_of(group, 3)) return 1;
    if (ext2_is_power_of(group, 5)) return 1;
    if (ext2_is_power_of(group, 7)) return 1;
    return 0;
}

static int ext2_write_bgd(void) {
    if (!mounted || !bgd_table) return 0;
    uint32_t bgd_bytes = bgd_count * sizeof(ext2_bgd_t);
    uint32_t alloc_sz = ((bgd_bytes + block_size - 1) / block_size) * block_size;
    uint32_t bgd_block = (block_size == 1024) ? 2 : 1;
    uint32_t num_bgd_blocks = alloc_sz / block_size;
    for (uint32_t b = 0; b < num_bgd_blocks; b++) {
        ext2_write_block(bgd_block + b, (const uint8_t*)bgd_table + (b * block_size));
    }
    return 1;
}

int ext2_sync(void) {
    if (!mounted) return -1;
    int err = 0;
    if (sb) {
        uint8_t* tmp = (uint8_t*)kmalloc(block_size);
        if (tmp) {
            uint32_t sb_block = (block_size == 1024) ? 1 : 0;
            if (!ext2_read_block(sb_block, tmp)) err = -1;
            uint32_t off = (block_size == 1024) ? 0 : 1024;
            memcpy(tmp + off, sb, sizeof(ext2_superblock_t));
            if (!ext2_write_block(sb_block, tmp)) err = -1;

            /* Also sync sparse backup superblocks and backup BGD tables */
            uint32_t bgd_bytes = bgd_count * sizeof(ext2_bgd_t);
            uint32_t alloc_sz = ((bgd_bytes + block_size - 1) / block_size) * block_size;
            uint32_t num_bgd_blocks = alloc_sz / block_size;

            for (uint32_t g = 1; g < bgd_count; g++) {
                if (ext2_group_has_super((int)g)) {
                    uint32_t first_blk = (block_size == 1024) ? (1 + g * sb->s_blocks_per_group) : (g * sb->s_blocks_per_group);
                    if (ext2_read_block(first_blk, tmp)) {
                        ext2_superblock_t* backup_sb = (ext2_superblock_t*)(tmp + off);
                        memcpy(backup_sb, sb, sizeof(ext2_superblock_t));
                        backup_sb->s_block_group_nr = (uint16_t)g;
                        if (!ext2_write_block(first_blk, tmp)) err = -1;

                        for (uint32_t b = 0; b < num_bgd_blocks; b++) {
                            if (!ext2_write_block(first_blk + 1 + b, (const uint8_t*)bgd_table + (b * block_size))) {
                                err = -1;
                            }
                        }
                    } else {
                        err = -1;
                    }
                }
            }
            kfree(tmp);
        } else {
            err = -1;
        }
    }
    if (!ext2_write_bgd()) err = -1;
    if (s_ext2_dev) {
        if (storage_flush(s_ext2_dev) != STORAGE_OK) {
            err = -1;
        }
    }
    return err;
}

/* ── Mount & Initialization ─────────────────────────────────────────────── */

int ext2_mount_device(storage_device_t* dev, uint32_t start_lba) {
    mounted = 0;
    s_ext2_dev = dev;
    s_ext2_start_lba = start_lba;

    if (sb) { kfree(sb); sb = NULL; }
    if (bgd_table) { kfree(bgd_table); bgd_table = NULL; }

    sb = (ext2_superblock_t*)kmalloc(1024);
    if (!sb) return -1;

    /* Read byte 1024 = LBA 2 (512-byte sectors) */
    if (!ext2_read_lba(2, 2, sb)) {
        kfree(sb); sb = NULL;
        return -1;
    }

    if (sb->s_magic != EXT2_SUPER_MAGIC) {
        kfree(sb); sb = NULL;
        return -2;
    }

    if (sb->s_blocks_count == 0 || sb->s_inodes_count == 0 ||
        sb->s_blocks_per_group == 0 || sb->s_inodes_per_group == 0) {
        kfree(sb); sb = NULL;
        return -3;
    }

    if (sb->s_log_block_size > 2) {
        /* Standard EXT2 block sizes are 1024, 2048, or 4096 (log_block_size 0..2) */
        kfree(sb); sb = NULL;
        return -3;
    }

    if (sb->s_first_data_block >= sb->s_blocks_count) {
        kfree(sb); sb = NULL;
        return -3;
    }

    block_size = 1024u << sb->s_log_block_size;
    if (block_size == 0) block_size = 1024;

    bgd_count = (sb->s_blocks_count + sb->s_blocks_per_group - 1) / sb->s_blocks_per_group;
    uint32_t bgd_by_inodes = (sb->s_inodes_count + sb->s_inodes_per_group - 1) / sb->s_inodes_per_group;
    if (bgd_by_inodes > bgd_count) bgd_count = bgd_by_inodes;
    if (bgd_count == 0) bgd_count = 1;

    if (bgd_count > 65536) {
        kfree(sb); sb = NULL;
        return -4;
    }

    uint32_t bgd_bytes = bgd_count * sizeof(ext2_bgd_t);
    uint32_t alloc_sz = ((bgd_bytes + block_size - 1) / block_size) * block_size;
    if (alloc_sz > 4 * 1024 * 1024) {
        kfree(sb); sb = NULL;
        return -4;
    }

    bgd_table = (ext2_bgd_t*)kmalloc(alloc_sz);
    if (!bgd_table) {
        kfree(sb); sb = NULL;
        return -4;
    }

    uint32_t bgd_block = (block_size == 1024) ? 2 : 1;
    uint32_t blocks_to_read = alloc_sz / block_size;
    for (uint32_t b = 0; b < blocks_to_read; b++) {
        if (!ext2_read_block(bgd_block + b, (uint8_t*)bgd_table + (b * block_size))) {
            kfree(bgd_table); bgd_table = NULL;
            kfree(sb); sb = NULL;
            return -5;
        }
    }

    /* Validate group descriptors to guard against corrupt pointers */
    for (uint32_t g = 0; g < bgd_count; g++) {
        if (bgd_table[g].bg_block_bitmap >= sb->s_blocks_count ||
            bgd_table[g].bg_inode_bitmap >= sb->s_blocks_count ||
            bgd_table[g].bg_inode_table >= sb->s_blocks_count) {
            kfree(bgd_table); bgd_table = NULL;
            kfree(sb); sb = NULL;
            return -6;
        }
    }

    mounted = 1;
    terminal_printf("[EXT2] Mounted on %s (LBA %u) - block_size=%u, inodes=%u, blocks=%u, groups=%u\n",
                    dev ? dev->name : "AHCI", start_lba, block_size,
                    sb->s_inodes_count, sb->s_blocks_count, bgd_count);
    return 0;
}

void ext2_init(void) {
    /* 1. Try primary storage device (index 0) with MBR partition table */
    storage_device_t* dev = storage_get_device(0);
    if (dev) {
        partition_info_t part_info;
        if (partition_inspect(dev, &part_info) == STORAGE_OK &&
            part_info.scheme == TABLE_SCHEME_MBR &&
            part_info.partition_count > 0) {
            for (int i = 0; i < part_info.partition_count; i++) {
                if (part_info.partitions[i].type_code == PART_TYPE_LINUX_NATIVE) {
                    uint32_t slba = (uint32_t)part_info.partitions[i].start_lba;
                    if (ext2_mount_device(dev, slba) == 0) {
                        return;
                    }
                }
            }
        }
        /* Fallback: try raw LBA 0 on device 0 */
        if (ext2_mount_device(dev, 0) == 0) return;
    }

    /* 2. Fallback: try AHCI raw disk */
    s_ext2_dev = NULL;
    s_ext2_start_lba = 0;
    ext2_mount_device(NULL, 0);
}

int ext2_is_mounted(void) {
    return mounted;
}

int ext2_get_stats(uint32_t* free_blocks, uint32_t* total_blocks, uint32_t* free_inodes) {
    if (!mounted || !sb) return -1;
    if (free_blocks) *free_blocks = sb->s_free_blocks_count;
    if (total_blocks) *total_blocks = sb->s_blocks_count;
    if (free_inodes) *free_inodes = sb->s_free_inodes_count;
    return 0;
}

/* ── Path Lookup & Traversal ────────────────────────────────────────────── */

static int ext2_lookup_entry_in_dir(uint32_t dir_ino, const char* name, uint32_t* out_ino, uint8_t* out_type) {
    ext2_inode_t dir;
    if (!ext2_read_inode(dir_ino, &dir)) return -1;
    if ((dir.i_mode & 0xF000) != EXT2_S_IFDIR) return -1;

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    uint32_t name_len = strlen(name);

    /* Search direct blocks 0..11 */
    for (int b = 0; b < 12; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) break;
        if (!ext2_read_block(bno, blk)) break;

        uint32_t off = 0;
        while (off < block_size) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len < 8 || off + de->rec_len > block_size) break;
            if (de->inode != 0 && de->name_len == name_len) {
                if (memcmp(de->name, name, name_len) == 0) {
                    if (out_ino) *out_ino = de->inode;
                    if (out_type) *out_type = de->file_type;
                    kfree(blk);
                    return 0;
                }
            }
            off += de->rec_len;
        }
    }

    /* Single indirect block (i_block[12]) */
    if (dir.i_block[12] != 0) {
        uint32_t* ind_blk = (uint32_t*)kmalloc(block_size);
        if (ind_blk && ext2_read_block(dir.i_block[12], ind_blk)) {
            uint32_t ptrs = block_size / 4;
            for (uint32_t i = 0; i < ptrs; i++) {
                uint32_t bno = ind_blk[i];
                if (bno == 0) break;
                if (!ext2_read_block(bno, blk)) break;
                uint32_t off = 0;
                while (off < block_size) {
                    ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
                    if (de->rec_len < 8 || off + de->rec_len > block_size) break;
                    if (de->inode != 0 && de->name_len == name_len) {
                        if (memcmp(de->name, name, name_len) == 0) {
                            if (out_ino) *out_ino = de->inode;
                            if (out_type) *out_type = de->file_type;
                            kfree(ind_blk);
                            kfree(blk);
                            return 0;
                        }
                    }
                    off += de->rec_len;
                }
            }
        }
        if (ind_blk) kfree(ind_blk);
    }

    kfree(blk);
    return -1;
}

int ext2_lookup(const char* path, uint32_t* out_ino, ext2_inode_t* out_inode) {
    if (!mounted || !path) return -1;

    while (*path == '/') path++;
    if (*path == '\0') {
        if (out_ino) *out_ino = 2;
        if (out_inode) ext2_read_inode(2, out_inode);
        return 0;
    }

    char buf[256];
    strncpy(buf, path, 255);
    buf[255] = '\0';

    uint32_t curr_ino = 2; /* Root inode */
    char* token = buf;
    char* next = NULL;

    while (token && *token) {
        next = strchr(token, '/');
        if (next) *next = '\0';

        if (strlen(token) > 0) {
            uint32_t next_ino = 0;
            if (ext2_lookup_entry_in_dir(curr_ino, token, &next_ino, NULL) != 0) {
                return -1;
            }
            curr_ino = next_ino;
        }

        token = next ? (next + 1) : NULL;
    }

    if (out_ino) *out_ino = curr_ino;
    if (out_inode) ext2_read_inode(curr_ino, out_inode);
    return 0;
}

/* ── File Reading ───────────────────────────────────────────────────────── */

int ext2_read_file(const char* path, uint8_t* buf, uint32_t max_len) {
    if (!mounted || !path || !buf) return -1;

    uint32_t ino = 0;
    ext2_inode_t fi;
    if (ext2_lookup(path, &ino, &fi) != 0) return -1;
    if ((fi.i_mode & 0xF000) != EXT2_S_IFREG && (fi.i_mode & 0xF000) != 0) return -1;

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    uint32_t total = fi.i_size < max_len ? fi.i_size : max_len;
    uint32_t read = 0;
    uint32_t ptrs_per_block = block_size / 4;

    /* Direct blocks 0..11 */
    for (int b = 0; b < 12 && read < total; b++) {
        uint32_t bno = fi.i_block[b];
        if (bno == 0) break;
        if (!ext2_read_block(bno, blk)) break;
        uint32_t chunk = block_size;
        if (read + chunk > total) chunk = total - read;
        memcpy(buf + read, blk, chunk);
        read += chunk;
    }

    /* Single indirect block (i_block[12]) */
    if (read < total && fi.i_block[12] != 0) {
        uint32_t* ind_blk = (uint32_t*)kmalloc(block_size);
        if (ind_blk && ext2_read_block(fi.i_block[12], ind_blk)) {
            for (uint32_t i = 0; i < ptrs_per_block && read < total; i++) {
                uint32_t bno = ind_blk[i];
                if (bno == 0) break;
                if (!ext2_read_block(bno, blk)) break;
                uint32_t chunk = block_size;
                if (read + chunk > total) chunk = total - read;
                memcpy(buf + read, blk, chunk);
                read += chunk;
            }
        }
        if (ind_blk) kfree(ind_blk);
    }

    /* Double indirect block (i_block[13]) */
    if (read < total && fi.i_block[13] != 0) {
        uint32_t* dind_blk = (uint32_t*)kmalloc(block_size);
        uint32_t* sind_blk = (uint32_t*)kmalloc(block_size);
        if (dind_blk && sind_blk && ext2_read_block(fi.i_block[13], dind_blk)) {
            for (uint32_t di = 0; di < ptrs_per_block && read < total; di++) {
                uint32_t sind_bno = dind_blk[di];
                if (sind_bno == 0) break;
                if (!ext2_read_block(sind_bno, sind_blk)) break;
                for (uint32_t si = 0; si < ptrs_per_block && read < total; si++) {
                    uint32_t bno = sind_blk[si];
                    if (bno == 0) break;
                    if (!ext2_read_block(bno, blk)) break;
                    uint32_t chunk = block_size;
                    if (read + chunk > total) chunk = total - read;
                    memcpy(buf + read, blk, chunk);
                    read += chunk;
                }
            }
        }
        if (dind_blk) kfree(dind_blk);
        if (sind_blk) kfree(sind_blk);
    }

    kfree(blk);
    return (int)read;
}

/* ── Directory Entry Insertion & Removal ────────────────────────────────── */

static int ext2_add_dir_entry(uint32_t dir_ino, uint32_t target_ino, const char* name, uint8_t file_type) {
    ext2_inode_t dir;
    if (!ext2_read_inode(dir_ino, &dir)) return -1;
    if ((dir.i_mode & 0xF000) != EXT2_S_IFDIR) return -1;

    uint8_t name_len = (uint8_t)strlen(name);
    uint16_t needed_len = (uint16_t)(8 + name_len);
    if (needed_len % 4) needed_len += 4 - (needed_len % 4);

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    for (int b = 0; b < 12; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) {
            /* Allocate new directory block */
            bno = ext2_alloc_block();
            if (bno == 0) { kfree(blk); return -1; }
            dir.i_block[b] = bno;
            dir.i_size += block_size;
            dir.i_blocks += (block_size / 512);
            ext2_write_inode(dir_ino, &dir);

            memset(blk, 0, block_size);
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)blk;
            de->inode     = target_ino;
            de->rec_len   = (uint16_t)block_size;
            de->name_len  = name_len;
            de->file_type = file_type;
            memcpy(de->name, name, name_len);
            ext2_write_block(bno, blk);
            kfree(blk);
            return 0;
        }

        if (!ext2_read_block(bno, blk)) continue;

        uint32_t off = 0;
        while (off < block_size) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len == 0) break;

            uint16_t actual_len = (uint16_t)(8 + de->name_len);
            if (actual_len % 4) actual_len += 4 - (actual_len % 4);
            uint16_t slack = de->rec_len - actual_len;

            if (slack >= needed_len) {
                de->rec_len = actual_len;
                ext2_dir_entry_t* ne = (ext2_dir_entry_t*)(blk + off + actual_len);
                ne->inode     = target_ino;
                ne->rec_len   = slack;
                ne->name_len  = name_len;
                ne->file_type = file_type;
                memcpy(ne->name, name, name_len);
                ext2_write_block(bno, blk);
                kfree(blk);
                return 0;
            }
            off += de->rec_len;
        }
    }

    kfree(blk);
    return -1;
}

static int ext2_remove_dir_entry(uint32_t dir_ino, const char* name) {
    ext2_inode_t dir;
    if (!ext2_read_inode(dir_ino, &dir)) return -1;

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    uint32_t name_len = strlen(name);

    for (int b = 0; b < 12; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) break;
        if (!ext2_read_block(bno, blk)) continue;

        uint32_t off = 0;
        ext2_dir_entry_t* prev = NULL;

        while (off < block_size) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len == 0) break;

            if (de->inode != 0 && de->name_len == name_len && memcmp(de->name, name, name_len) == 0) {
                /* Found matching entry */
                if (prev) {
                    prev->rec_len += de->rec_len;
                } else {
                    de->inode = 0;
                }
                ext2_write_block(bno, blk);
                kfree(blk);
                return 0;
            }
            prev = de;
            off += de->rec_len;
        }
    }

    kfree(blk);
    return -1;
}

/* ── File Writing & Creation ────────────────────────────────────────────── */

static void split_path(const char* path, char* parent, char* filename) {
    while (*path == '/') path++;
    const char* last_slash = strrchr(path, '/');
    if (last_slash) {
        size_t plen = last_slash - path;
        memcpy(parent, path, plen);
        parent[plen] = '\0';
        strcpy(filename, last_slash + 1);
    } else {
        strcpy(parent, "");
        strcpy(filename, path);
    }
}

int ext2_write_file(const char* path, const uint8_t* buf, uint32_t len) {
    if (!mounted || !path) return -1;

    uint32_t target_ino = 0;
    ext2_inode_t fi;

    if (ext2_lookup(path, &target_ino, &fi) == 0) {
        /* File exists: write/update content */
        uint8_t* blk = (uint8_t*)kmalloc(block_size);
        if (!blk) return -1;

        uint32_t written = 0;
        uint32_t blocks_needed = (len + block_size - 1) / block_size;
        if (blocks_needed == 0 && len > 0) blocks_needed = 1;

        for (uint32_t b = 0; b < 12 && written < len; b++) {
            if (fi.i_block[b] == 0) {
                fi.i_block[b] = ext2_alloc_block();
                if (fi.i_block[b] == 0) { kfree(blk); return -1; }
            }
            memset(blk, 0, block_size);
            uint32_t chunk = block_size;
            if (written + chunk > len) chunk = len - written;
            if (buf && chunk > 0) memcpy(blk, buf + written, chunk);
            ext2_write_block(fi.i_block[b], blk);
            written += chunk;
        }

        /* Free extra direct blocks if shrinking */
        for (uint32_t b = blocks_needed; b < 12; b++) {
            if (fi.i_block[b] != 0) {
                ext2_free_block(fi.i_block[b]);
                fi.i_block[b] = 0;
            }
        }

        fi.i_size = len;
        fi.i_blocks = blocks_needed * (block_size / 512);
        ext2_write_inode(target_ino, &fi);
        ext2_sync();
        kfree(blk);
        return (int)written;
    } else {
        /* File does not exist: create it */
        return ext2_create_file(path, buf, len);
    }
}

int ext2_create_file(const char* path, const uint8_t* buf, uint32_t len) {
    if (!mounted || !path) return -1;

    char parent[256];
    char filename[64];
    split_path(path, parent, filename);

    uint32_t parent_ino = 2;
    if (strlen(parent) > 0) {
        if (ext2_lookup(parent, &parent_ino, NULL) != 0) {
            return -1;
        }
    }

    uint32_t new_ino = ext2_alloc_inode();
    if (new_ino == 0) return -1;

    ext2_inode_t fi;
    memset(&fi, 0, sizeof(fi));
    fi.i_mode = EXT2_S_IFREG | 0644;
    fi.i_links_count = 1;
    fi.i_size = len;

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    uint32_t written = 0;
    uint32_t blocks_needed = (len + block_size - 1) / block_size;
    if (blocks_needed == 0 && len > 0) blocks_needed = 1;

    for (uint32_t b = 0; b < 12 && written < len && b < blocks_needed; b++) {
        fi.i_block[b] = ext2_alloc_block();
        if (fi.i_block[b] == 0) { kfree(blk); return -1; }
        memset(blk, 0, block_size);
        uint32_t chunk = block_size;
        if (written + chunk > len) chunk = len - written;
        if (buf && chunk > 0) memcpy(blk, buf + written, chunk);
        ext2_write_block(fi.i_block[b], blk);
        written += chunk;
    }

    fi.i_blocks = blocks_needed * (block_size / 512);
    ext2_write_inode(new_ino, &fi);

    /* Add to parent directory */
    if (ext2_add_dir_entry(parent_ino, new_ino, filename, EXT2_FT_REG_FILE) != 0) {
        kfree(blk);
        return -1;
    }

    ext2_sync();
    kfree(blk);
    return (int)written;
}

int ext2_delete_file(const char* path) {
    if (!mounted || !path) return -1;

    char parent[256];
    char filename[64];
    split_path(path, parent, filename);

    uint32_t parent_ino = 2;
    if (strlen(parent) > 0) {
        if (ext2_lookup(parent, &parent_ino, NULL) != 0) return -1;
    }

    uint32_t target_ino = 0;
    ext2_inode_t fi;
    if (ext2_lookup_entry_in_dir(parent_ino, filename, &target_ino, NULL) != 0) return -1;
    if (!ext2_read_inode(target_ino, &fi)) return -1;

    /* Remove directory entry */
    if (ext2_remove_dir_entry(parent_ino, filename) != 0) return -1;

    if (fi.i_links_count > 0) fi.i_links_count--;

    if (fi.i_links_count == 0) {
        /* Free direct blocks */
        for (int b = 0; b < 12; b++) {
            if (fi.i_block[b] != 0) {
                ext2_free_block(fi.i_block[b]);
                fi.i_block[b] = 0;
            }
        }
        /* Free single indirect blocks */
        if (fi.i_block[12] != 0) {
            uint32_t* ind = (uint32_t*)kmalloc(block_size);
            if (ind && ext2_read_block(fi.i_block[12], ind)) {
                uint32_t ptrs = block_size / 4;
                for (uint32_t i = 0; i < ptrs; i++) {
                    if (ind[i] != 0) ext2_free_block(ind[i]);
                }
            }
            if (ind) kfree(ind);
            ext2_free_block(fi.i_block[12]);
            fi.i_block[12] = 0;
        }
        /* Free inode and clear on disk */
        ext2_free_inode(target_ino);
        memset(&fi, 0, sizeof(fi));
        ext2_write_inode(target_ino, &fi);
    } else {
        ext2_write_inode(target_ino, &fi);
    }

    ext2_sync();
    return 0;
}

int ext2_mkdir(const char* path, uint16_t mode) {
    if (!mounted || !path) return -1;

    char parent[256];
    char dirname[64];
    split_path(path, parent, dirname);

    uint32_t parent_ino = 2;
    if (strlen(parent) > 0) {
        if (ext2_lookup(parent, &parent_ino, NULL) != 0) return -1;
    }

    uint32_t new_ino = ext2_alloc_inode();
    if (new_ino == 0) return -1;

    uint32_t new_bno = ext2_alloc_block();
    if (new_bno == 0) { ext2_free_inode(new_ino); return -1; }

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    memset(blk, 0, block_size);
    /* Entry 1: . */
    ext2_dir_entry_t* e1 = (ext2_dir_entry_t*)&blk[0];
    e1->inode     = new_ino;
    e1->rec_len   = 12;
    e1->name_len  = 1;
    e1->file_type = EXT2_FT_DIR;
    e1->name[0]   = '.';

    /* Entry 2: .. */
    ext2_dir_entry_t* e2 = (ext2_dir_entry_t*)&blk[12];
    e2->inode     = parent_ino;
    e2->rec_len   = (uint16_t)(block_size - 12);
    e2->name_len  = 2;
    e2->file_type = EXT2_FT_DIR;
    e2->name[0]   = '.';
    e2->name[1]   = '.';

    ext2_write_block(new_bno, blk);
    kfree(blk);

    ext2_inode_t di;
    memset(&di, 0, sizeof(di));
    di.i_mode        = EXT2_S_IFDIR | (mode ? mode : 0755);
    di.i_links_count = 2;
    di.i_size        = block_size;
    di.i_blocks      = (block_size / 512);
    di.i_block[0]    = new_bno;
    ext2_write_inode(new_ino, &di);

    /* Add entry into parent directory */
    ext2_add_dir_entry(parent_ino, new_ino, dirname, EXT2_FT_DIR);

    /* Update parent link count */
    ext2_inode_t parent_inode;
    if (ext2_read_inode(parent_ino, &parent_inode)) {
        parent_inode.i_links_count++;
        ext2_write_inode(parent_ino, &parent_inode);
    }

    ext2_sync();
    return 0;
}

int ext2_ls_dir(const char* path, char names[][64], int max_entries) {
    if (!mounted || !names || max_entries <= 0) return -1;

    uint32_t dir_ino = 2;
    if (path && strlen(path) > 0 && strcmp(path, "/") != 0) {
        if (ext2_lookup(path, &dir_ino, NULL) != 0) return -1;
    }

    ext2_inode_t dir;
    if (!ext2_read_inode(dir_ino, &dir)) return -1;
    if ((dir.i_mode & 0xF000) != EXT2_S_IFDIR) return -1;

    uint8_t* blk = (uint8_t*)kmalloc(block_size);
    if (!blk) return -1;

    int count = 0;
    for (int b = 0; b < 12 && count < max_entries; b++) {
        uint32_t bno = dir.i_block[b];
        if (bno == 0) break;
        if (!ext2_read_block(bno, blk)) break;

        uint32_t off = 0;
        while (off < block_size && count < max_entries) {
            ext2_dir_entry_t* de = (ext2_dir_entry_t*)(blk + off);
            if (de->rec_len == 0) break;
            if (de->inode != 0 && de->name_len > 0) {
                int len = de->name_len < 63 ? de->name_len : 63;
                memcpy(names[count], de->name, len);
                names[count][len] = '\0';
                count++;
            }
            off += de->rec_len;
        }
    }

    kfree(blk);
    return count;
}

int ext2_ls(char names[][13], int max_entries) {
    char long_names[128][64];
    int cap = max_entries < 128 ? max_entries : 128;
    int n = ext2_ls_dir("", long_names, cap);
    if (n < 0) return 0;
    for (int i = 0; i < n && i < max_entries; i++) {
        strncpy(names[i], long_names[i], 12);
        names[i][12] = '\0';
    }
    return n;
}

int ext2_chmod(const char* path, uint16_t mode) {
    uint32_t ino = 0;
    ext2_inode_t fi;
    if (ext2_lookup(path, &ino, &fi) != 0) return -1;
    fi.i_mode = (fi.i_mode & 0xF000) | (mode & 0x0FFF);
    return ext2_write_inode(ino, &fi) ? 0 : -1;
}

int ext2_chown(const char* path, uint16_t uid, uint16_t gid) {
    uint32_t ino = 0;
    ext2_inode_t fi;
    if (ext2_lookup(path, &ino, &fi) != 0) return -1;
    fi.i_uid = uid;
    fi.i_gid = gid;
    return ext2_write_inode(ino, &fi) ? 0 : -1;
}

/* ── Validation Audit ───────────────────────────────────────────────────── */

int ext2_validate_root(void) {
    if (!mounted || !sb) return 0;
    if (sb->s_magic != EXT2_SUPER_MAGIC) return 0;

    /* 1. Inode 2 must be a directory */
    ext2_inode_t root_inode;
    if (!ext2_read_inode(2, &root_inode)) return 0;
    if ((root_inode.i_mode & 0xF000) != EXT2_S_IFDIR) return 0;

    /* 2. Check /bin, /etc, /boot exist */
    uint32_t bin_ino = 0, etc_ino = 0, boot_ino = 0;
    if (ext2_lookup("bin", &bin_ino, NULL) != 0) return 0;
    if (ext2_lookup("etc", &etc_ino, NULL) != 0) return 0;
    if (ext2_lookup("boot", &boot_ino, NULL) != 0) return 0;

    /* 3. Check /bin/init.elf exists and has valid ELF header */
    uint32_t init_ino = 0;
    ext2_inode_t init_inode;
    const char* init_path = "bin/init.elf";
    if (ext2_lookup(init_path, &init_ino, &init_inode) != 0) {
        init_path = "bin/init";
        if (ext2_lookup(init_path, &init_ino, &init_inode) != 0) {
            return 0;
        }
    }

    if (init_inode.i_size < sizeof(Elf32_Ehdr)) return 0;

    Elf32_Ehdr ehdr;
    int r = ext2_read_file(init_path, (uint8_t*)&ehdr, sizeof(Elf32_Ehdr));
    if (r < (int)sizeof(Elf32_Ehdr)) return 0;
    if (ehdr.e_ident_mag != ELF_MAGIC) return 0;
    if (ehdr.e_ident_class != 1) return 0; /* 32-bit ELF */
    if (ehdr.e_machine != 3) return 0;     /* EM_386 */
    if (ehdr.e_phnum == 0 || ehdr.e_phnum > 64) return 0;
    if (ehdr.e_phoff + ((uint32_t)ehdr.e_phnum * sizeof(Elf32_Phdr)) > init_inode.i_size) return 0;

    return 1; /* All root checks passed! */
}

/* ── Journal Stub API ───────────────────────────────────────────────────── */
void ext2_journal_init(void) {}
void ext2_journal_replay(void) {}
int  ext2_journal_start_transaction(void) { return 0; }
int  ext2_journal_commit_transaction(void) { return 0; }
void ext2_journal_log_block(uint32_t block_no, const uint8_t* data) { (void)block_no; (void)data; }
