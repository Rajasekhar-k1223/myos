#include "ext2.h"
#include "arch/x86_64/memory/heap64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static block_device_t*   s_ext2_dev       = NULL;
static uint64_t          s_ext2_start_lba = 0;
static ext2_superblock_t s_sb;
static ext2_bgd_t*       s_bgd_table      = NULL;
static uint32_t          s_block_size     = 1024;
static uint32_t          s_bgd_count      = 0;
static bool              s_mounted        = false;

static int ext2_read_block(uint32_t block_no, void* buf) {
    if (!s_ext2_dev) return BLOCK_ERR_IO;
    uint32_t sects_per_block = s_block_size / 512;
    uint64_t target_lba = s_ext2_start_lba + ((uint64_t)block_no * sects_per_block);
    return s_ext2_dev->ops->read(s_ext2_dev, target_lba, sects_per_block, buf);
}

static int ext2_write_block(uint32_t block_no, const void* buf) {
    if (!s_ext2_dev) return BLOCK_ERR_IO;
    uint32_t sects_per_block = s_block_size / 512;
    uint64_t target_lba = s_ext2_start_lba + ((uint64_t)block_no * sects_per_block);
    return s_ext2_dev->ops->write(s_ext2_dev, target_lba, sects_per_block, buf);
}

static int ext2_read_inode(uint32_t ino, ext2_inode_t* out_inode) {
    if (!s_mounted || ino == 0 || ino > s_sb.s_inodes_count) return -1;

    uint32_t group = (ino - 1) / s_sb.s_inodes_per_group;
    uint32_t index = (ino - 1) % s_sb.s_inodes_per_group;
    if (group >= s_bgd_count) return -1;

    uint32_t inode_size  = (s_sb.s_rev_level >= 1 && s_sb.s_inode_size > 0) ? s_sb.s_inode_size : 128;
    uint32_t table_block = s_bgd_table[group].bg_inode_table;
    uint32_t block_off   = (index * inode_size) / s_block_size;
    uint32_t inner_off   = (index * inode_size) % s_block_size;

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    if (ext2_read_block(table_block + block_off, blk) != BLOCK_OK) {
        kfree64(blk);
        return -1;
    }

    memcpy(out_inode, blk + inner_off, sizeof(ext2_inode_t));
    kfree64(blk);
    return 0;
}

static int ext2_write_inode(uint32_t ino, const ext2_inode_t* in_inode) {
    if (!s_mounted || ino == 0 || ino > s_sb.s_inodes_count) return -1;

    uint32_t group = (ino - 1) / s_sb.s_inodes_per_group;
    uint32_t index = (ino - 1) % s_sb.s_inodes_per_group;
    if (group >= s_bgd_count) return -1;

    uint32_t inode_size  = (s_sb.s_rev_level >= 1 && s_sb.s_inode_size > 0) ? s_sb.s_inode_size : 128;
    uint32_t table_block = s_bgd_table[group].bg_inode_table;
    uint32_t block_off   = (index * inode_size) / s_block_size;
    uint32_t inner_off   = (index * inode_size) % s_block_size;

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    if (ext2_read_block(table_block + block_off, blk) != BLOCK_OK) {
        kfree64(blk);
        return -1;
    }

    memcpy(blk + inner_off, in_inode, sizeof(ext2_inode_t));
    int res = ext2_write_block(table_block + block_off, blk);
    kfree64(blk);
    return (res == BLOCK_OK) ? 0 : -1;
}

static uint32_t ext2_alloc_block(void) {
    for (uint32_t g = 0; g < s_bgd_count; g++) {
        if (s_bgd_table[g].bg_free_blocks_count == 0) continue;

        uint8_t* bitmap = (uint8_t*)kmalloc64(s_block_size);
        if (!bitmap) return 0;

        if (ext2_read_block(s_bgd_table[g].bg_block_bitmap, bitmap) != BLOCK_OK) {
            kfree64(bitmap);
            return 0;
        }

        for (uint32_t i = 0; i < s_sb.s_blocks_per_group; i++) {
            if (!(bitmap[i / 8] & (1 << (i % 8)))) {
                bitmap[i / 8] |= (1 << (i % 8));
                ext2_write_block(s_bgd_table[g].bg_block_bitmap, bitmap);
                kfree64(bitmap);

                s_bgd_table[g].bg_free_blocks_count--;
                s_sb.s_free_blocks_count--;
                ext2_64_sync();

                uint32_t blk_num = (g * s_sb.s_blocks_per_group) + i + s_sb.s_first_data_block;
                /* Zero out allocated block */
                uint8_t* zero_buf = (uint8_t*)kzalloc64(s_block_size);
                if (zero_buf) {
                    ext2_write_block(blk_num, zero_buf);
                    kfree64(zero_buf);
                }
                return blk_num;
            }
        }
        kfree64(bitmap);
    }
    return 0;
}

static uint32_t ext2_alloc_inode(void) {
    for (uint32_t g = 0; g < s_bgd_count; g++) {
        if (s_bgd_table[g].bg_free_inodes_count == 0) continue;

        uint8_t* bitmap = (uint8_t*)kmalloc64(s_block_size);
        if (!bitmap) return 0;

        if (ext2_read_block(s_bgd_table[g].bg_inode_bitmap, bitmap) != BLOCK_OK) {
            kfree64(bitmap);
            return 0;
        }

        for (uint32_t i = 0; i < s_sb.s_inodes_per_group; i++) {
            if (!(bitmap[i / 8] & (1 << (i % 8)))) {
                bitmap[i / 8] |= (1 << (i % 8));
                ext2_write_block(s_bgd_table[g].bg_inode_bitmap, bitmap);
                kfree64(bitmap);

                s_bgd_table[g].bg_free_inodes_count--;
                s_sb.s_free_inodes_count--;
                ext2_64_sync();

                return (g * s_sb.s_inodes_per_group) + i + 1;
            }
        }
        kfree64(bitmap);
    }
    return 0;
}

static void ext2_free_block(uint32_t block_no) {
    if (block_no < s_sb.s_first_data_block) return;
    uint32_t adj   = block_no - s_sb.s_first_data_block;
    uint32_t group = adj / s_sb.s_blocks_per_group;
    uint32_t index = adj % s_sb.s_blocks_per_group;
    if (group >= s_bgd_count) return;

    uint8_t* bitmap = (uint8_t*)kmalloc64(s_block_size);
    if (!bitmap) return;

    if (ext2_read_block(s_bgd_table[group].bg_block_bitmap, bitmap) == BLOCK_OK) {
        bitmap[index / 8] &= ~(1 << (index % 8));
        ext2_write_block(s_bgd_table[group].bg_block_bitmap, bitmap);
        s_bgd_table[group].bg_free_blocks_count++;
        s_sb.s_free_blocks_count++;
    }
    kfree64(bitmap);
}

static void ext2_free_inode(uint32_t ino) {
    if (ino == 0 || ino > s_sb.s_inodes_count) return;
    uint32_t group = (ino - 1) / s_sb.s_inodes_per_group;
    uint32_t index = (ino - 1) % s_sb.s_inodes_per_group;
    if (group >= s_bgd_count) return;

    uint8_t* bitmap = (uint8_t*)kmalloc64(s_block_size);
    if (!bitmap) return;

    if (ext2_read_block(s_bgd_table[group].bg_inode_bitmap, bitmap) == BLOCK_OK) {
        bitmap[index / 8] &= ~(1 << (index % 8));
        ext2_write_block(s_bgd_table[group].bg_inode_bitmap, bitmap);
        s_bgd_table[group].bg_free_inodes_count++;
        s_sb.s_free_inodes_count++;
    }
    kfree64(bitmap);

    ext2_inode_t zero_node;
    memset(&zero_node, 0, sizeof(zero_node));
    ext2_write_inode(ino, &zero_node);
}

static uint32_t ext2_lookup_entry_in_dir(uint32_t dir_ino, const char* name, uint8_t* out_type) {
    ext2_inode_t dir_node;
    if (ext2_read_inode(dir_ino, &dir_node) != 0) return 0;
    if (!(dir_node.i_mode & EXT2_S_IFDIR)) return 0;

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return 0;

    size_t target_len = strlen(name);

    for (int b = 0; b < 12; b++) {
        uint32_t blk_num = dir_node.i_block[b];
        if (blk_num == 0) break;

        if (ext2_read_block(blk_num, blk) != BLOCK_OK) continue;

        uint32_t offset = 0;
        while (offset < s_block_size) {
            ext2_dir_entry_t* entry = (ext2_dir_entry_t*)(blk + offset);
            if (entry->rec_len == 0) break;

            if (entry->inode != 0 && entry->name_len == target_len) {
                if (strncmp(entry->name, name, target_len) == 0) {
                    uint32_t found_ino = entry->inode;
                    if (out_type) *out_type = entry->file_type;
                    kfree64(blk);
                    return found_ino;
                }
            }
            offset += entry->rec_len;
        }
    }

    kfree64(blk);
    return 0;
}

static uint32_t ext2_resolve_path(const char* path, uint32_t* out_parent_ino, char* out_filename) {
    if (!s_mounted || !path) return 0;
    while (*path == '/') path++;

    if (*path == '\0') {
        if (out_parent_ino) *out_parent_ino = 2;
        if (out_filename) out_filename[0] = '\0';
        return 2; /* EXT2 Root Inode is 2 */
    }

    uint32_t curr_ino = 2;
    uint32_t parent_ino = 2;
    char token[64];

    while (*path) {
        size_t t = 0;
        while (*path && *path != '/' && t < 63) {
            token[t++] = *path++;
        }
        token[t] = '\0';
        while (*path == '/') path++;

        parent_ino = curr_ino;
        uint8_t type = 0;
        uint32_t next = ext2_lookup_entry_in_dir(curr_ino, token, &type);
        if (*path == '\0') {
            if (out_parent_ino) *out_parent_ino = parent_ino;
            if (out_filename) strncpy(out_filename, token, 63);
            return next;
        }

        if (next == 0) return 0;
        curr_ino = next;
    }

    return curr_ino;
}

int ext2_64_mount(block_device_t* dev, uint64_t start_lba) {
    if (!dev) return BLOCK_ERR_INVALID;
    s_mounted = false;
    s_ext2_dev = dev;
    s_ext2_start_lba = start_lba;

    /* Read Superblock at offset 1024 bytes (LBA 2 relative to partition start) */
    uint8_t sb_buf[1024];
    if (dev->ops->read(dev, start_lba + 2, 2, sb_buf) != BLOCK_OK) {
        serial64_print("[EXT2-64] Failed to read superblock!\n");
        return -1;
    }

    memcpy(&s_sb, sb_buf, sizeof(ext2_superblock_t));
    if (s_sb.s_magic != EXT2_SUPER_MAGIC) {
        serial64_print("[EXT2-64] Invalid superblock magic: 0x");
        serial64_print_hex(s_sb.s_magic);
        serial64_print(" (expected 0xEF53)\n");
        return -2;
    }

    s_block_size = 1024 << s_sb.s_log_block_size;
    s_bgd_count  = (s_sb.s_blocks_count + s_sb.s_blocks_per_group - 1) / s_sb.s_blocks_per_group;

    /* Load Block Group Descriptors table */
    size_t bgd_size_bytes = s_bgd_count * sizeof(ext2_bgd_t);
    size_t bgd_blocks = (bgd_size_bytes + s_block_size - 1) / s_block_size;
    uint32_t bgd_start_block = (s_block_size == 1024) ? 2 : 1;

    if (s_bgd_table) kfree64(s_bgd_table);
    s_bgd_table = (ext2_bgd_t*)kmalloc64(bgd_blocks * s_block_size);
    if (!s_bgd_table) return -3;

    for (size_t b = 0; b < bgd_blocks; b++) {
        if (ext2_read_block(bgd_start_block + b, ((uint8_t*)s_bgd_table) + (b * s_block_size)) != BLOCK_OK) {
            kfree64(s_bgd_table);
            s_bgd_table = NULL;
            return -4;
        }
    }

    s_mounted = true;
    serial64_print("[EXT2-64] Mounted on ");
    serial64_print(dev->name);
    serial64_print(" (LBA ");
    serial64_print_dec(start_lba);
    serial64_print("): BlockSize=");
    serial64_print_dec(s_block_size);
    serial64_print(", Inodes=");
    serial64_print_dec(s_sb.s_inodes_count);
    serial64_print(", Blocks=");
    serial64_print_dec(s_sb.s_blocks_count);
    serial64_print(", Groups=");
    serial64_print_dec(s_bgd_count);
    serial64_print("\n");

    return 0;
}

void ext2_64_unmount(void) {
    if (s_mounted) {
        ext2_64_sync();
        if (s_bgd_table) {
            kfree64(s_bgd_table);
            s_bgd_table = NULL;
        }
        s_mounted = false;
        s_ext2_dev = NULL;
    }
}

bool ext2_64_is_mounted(void) {
    return s_mounted;
}

int ext2_64_sync(void) {
    if (!s_mounted || !s_ext2_dev) return -1;
    if (s_ext2_dev->read_only) return 0;

    /* Write updated Superblock */
    uint8_t sb_buf[1024];
    memset(sb_buf, 0, sizeof(sb_buf));
    memcpy(sb_buf, &s_sb, sizeof(ext2_superblock_t));
    s_ext2_dev->ops->write(s_ext2_dev, s_ext2_start_lba + 2, 2, sb_buf);

    /* Write updated BGD table */
    if (s_bgd_table) {
        size_t bgd_size_bytes = s_bgd_count * sizeof(ext2_bgd_t);
        size_t bgd_blocks = (bgd_size_bytes + s_block_size - 1) / s_block_size;
        uint32_t bgd_start_block = (s_block_size == 1024) ? 2 : 1;
        for (size_t b = 0; b < bgd_blocks; b++) {
            ext2_write_block(bgd_start_block + b, ((uint8_t*)s_bgd_table) + (b * s_block_size));
        }
    }

    s_ext2_dev->ops->flush(s_ext2_dev);
    return 0;
}

bool ext2_64_validate_root(void) {
    if (!s_mounted) return false;

    /* Verify presence of essential directories: bin, etc, boot, var */
    uint32_t bin_ino  = ext2_lookup_entry_in_dir(2, "bin", NULL);
    uint32_t etc_ino  = ext2_lookup_entry_in_dir(2, "etc", NULL);
    uint32_t boot_ino = ext2_lookup_entry_in_dir(2, "boot", NULL);
    uint32_t var_ino  = ext2_lookup_entry_in_dir(2, "var", NULL);

    serial64_print("[EXT2-64] Root hierarchy audit: bin=");
    serial64_print_dec(bin_ino);
    serial64_print(", etc=");
    serial64_print_dec(etc_ino);
    serial64_print(", boot=");
    serial64_print_dec(boot_ino);
    serial64_print(", var=");
    serial64_print_dec(var_ino);
    serial64_print("\n");

    return (bin_ino > 0 && etc_ino > 0);
}

int ext2_64_read_file(const char* path, void* buf, size_t offset, size_t count) {
    if (!s_mounted || !path || !buf) return -1;

    uint32_t ino = ext2_resolve_path(path, NULL, NULL);
    if (ino == 0) return -1;

    ext2_inode_t node;
    if (ext2_read_inode(ino, &node) != 0) return -1;
    if (node.i_mode & EXT2_S_IFDIR) return -2;

    if (offset >= node.i_size) return 0;
    if (offset + count > node.i_size) {
        count = node.i_size - offset;
    }

    uint8_t* dst = (uint8_t*)buf;
    size_t bytes_read = 0;

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    while (bytes_read < count) {
        size_t cur_pos = offset + bytes_read;
        uint32_t blk_index = cur_pos / s_block_size;
        uint32_t blk_off   = cur_pos % s_block_size;
        size_t to_copy     = s_block_size - blk_off;
        if (to_copy > (count - bytes_read)) to_copy = count - bytes_read;

        uint32_t n_ptrs = s_block_size / 4;
        uint32_t phys_blk = 0;
        if (blk_index < 12) {
            phys_blk = node.i_block[blk_index];
        } else if (blk_index < 12 + n_ptrs) {
            /* Single indirect */
            uint32_t ind_blk = node.i_block[12];
            if (ind_blk != 0) {
                uint32_t* ind_table = (uint32_t*)kmalloc64(s_block_size);
                if (ind_table) {
                    if (ext2_read_block(ind_blk, ind_table) == BLOCK_OK) {
                        phys_blk = ind_table[blk_index - 12];
                    }
                    kfree64(ind_table);
                }
            }
        } else if (blk_index < 12 + n_ptrs + (n_ptrs * n_ptrs)) {
            /* Double indirect */
            uint32_t dind_blk = node.i_block[13];
            if (dind_blk != 0) {
                uint32_t dind_idx = blk_index - (12 + n_ptrs);
                uint32_t l1_idx = dind_idx / n_ptrs;
                uint32_t l2_idx = dind_idx % n_ptrs;

                uint32_t* dind_table = (uint32_t*)kmalloc64(s_block_size);
                if (dind_table) {
                    if (ext2_read_block(dind_blk, dind_table) == BLOCK_OK) {
                        uint32_t ind_blk = dind_table[l1_idx];
                        if (ind_blk != 0) {
                            uint32_t* ind_table = (uint32_t*)kmalloc64(s_block_size);
                            if (ind_table) {
                                if (ext2_read_block(ind_blk, ind_table) == BLOCK_OK) {
                                    phys_blk = ind_table[l2_idx];
                                }
                                kfree64(ind_table);
                            }
                        }
                    }
                    kfree64(dind_table);
                }
            }
        }

        if (phys_blk != 0) {
            if (ext2_read_block(phys_blk, blk) == BLOCK_OK) {
                memcpy(dst + bytes_read, blk + blk_off, to_copy);
            } else {
                memset(dst + bytes_read, 0, to_copy);
            }
        } else {
            memset(dst + bytes_read, 0, to_copy);
        }

        bytes_read += to_copy;
    }

    kfree64(blk);
    return (int)bytes_read;
}

static int ext2_add_dir_entry(uint32_t parent_ino, uint32_t ino, const char* name, uint8_t file_type) {
    ext2_inode_t parent;
    if (ext2_read_inode(parent_ino, &parent) != 0) return -1;

    size_t name_len = strlen(name);
    uint16_t needed_len = 8 + ((name_len + 3) & ~3ULL);

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    for (int b = 0; b < 12; b++) {
        uint32_t blk_num = parent.i_block[b];
        if (blk_num == 0) {
            /* Allocate new directory block */
            blk_num = ext2_alloc_block();
            if (blk_num == 0) { kfree64(blk); return -1; }
            parent.i_block[b] = blk_num;
            parent.i_size += s_block_size;
            parent.i_blocks += s_block_size / 512;
            ext2_write_inode(parent_ino, &parent);

            memset(blk, 0, s_block_size);
            ext2_dir_entry_t* entry = (ext2_dir_entry_t*)blk;
            entry->inode     = ino;
            entry->rec_len   = s_block_size;
            entry->name_len  = name_len;
            entry->file_type = file_type;
            memcpy(entry->name, name, name_len);

            ext2_write_block(blk_num, blk);
            kfree64(blk);
            return 0;
        }

        if (ext2_read_block(blk_num, blk) != BLOCK_OK) continue;

        uint32_t offset = 0;
        while (offset < s_block_size) {
            ext2_dir_entry_t* entry = (ext2_dir_entry_t*)(blk + offset);
            uint16_t actual_used = 8 + ((entry->name_len + 3) & ~3ULL);

            if (entry->rec_len >= actual_used + needed_len) {
                uint16_t remaining = entry->rec_len - actual_used;
                entry->rec_len = actual_used;

                ext2_dir_entry_t* new_entry = (ext2_dir_entry_t*)(blk + offset + actual_used);
                new_entry->inode     = ino;
                new_entry->rec_len   = remaining;
                new_entry->name_len  = name_len;
                new_entry->file_type = file_type;
                memcpy(new_entry->name, name, name_len);

                ext2_write_block(blk_num, blk);
                kfree64(blk);
                return 0;
            }
            offset += entry->rec_len;
        }
    }

    kfree64(blk);
    return -1;
}

int ext2_64_create_file(const char* path, const void* buf, size_t count) {
    if (!s_mounted || !path) return -1;

    uint32_t parent_ino = 0;
    char filename[64];
    uint32_t existing = ext2_resolve_path(path, &parent_ino, filename);

    if (existing > 0) {
        /* Overwrite existing file */
        return ext2_64_write_file(path, buf, 0, count);
    }

    if (parent_ino == 0 || filename[0] == '\0') return -1;

    uint32_t new_ino = ext2_alloc_inode();
    if (new_ino == 0) return -1;

    ext2_inode_t node;
    memset(&node, 0, sizeof(node));
    node.i_mode = EXT2_S_IFREG | 0644;
    node.i_links_count = 1;
    node.i_size = count;

    if (count > 0) {
        uint32_t blks_needed = (count + s_block_size - 1) / s_block_size;
        for (uint32_t b = 0; b < blks_needed && b < 12; b++) {
            uint32_t nb = ext2_alloc_block();
            if (nb == 0) break;
            node.i_block[b] = nb;
            node.i_blocks += s_block_size / 512;

            size_t off = b * s_block_size;
            size_t len = (count - off > s_block_size) ? s_block_size : (count - off);

            uint8_t* blk = (uint8_t*)kzalloc64(s_block_size);
            if (blk) {
                if (buf) memcpy(blk, ((const uint8_t*)buf) + off, len);
                ext2_write_block(nb, blk);
                kfree64(blk);
            }
        }
    }

    ext2_write_inode(new_ino, &node);
    ext2_add_dir_entry(parent_ino, new_ino, filename, EXT2_FT_REG_FILE);
    ext2_64_sync();

    return 0;
}

int ext2_64_write_file(const char* path, const void* buf, size_t offset, size_t count) {
    if (!s_mounted || !path || !buf) return -1;

    uint32_t ino = ext2_resolve_path(path, NULL, NULL);
    if (ino == 0) return -1;

    ext2_inode_t node;
    if (ext2_read_inode(ino, &node) != 0) return -1;
    if (node.i_mode & EXT2_S_IFDIR) return -2;

    size_t end_pos = offset + count;
    uint32_t blks_needed = (end_pos + s_block_size - 1) / s_block_size;

    for (uint32_t b = 0; b < blks_needed && b < 12; b++) {
        if (node.i_block[b] == 0) {
            uint32_t nb = ext2_alloc_block();
            if (nb == 0) break;
            node.i_block[b] = nb;
            node.i_blocks += s_block_size / 512;
        }

        size_t b_start = b * s_block_size;
        size_t b_end   = b_start + s_block_size;

        if (end_pos > b_start && offset < b_end) {
            uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
            if (!blk) continue;
            ext2_read_block(node.i_block[b], blk);

            size_t in_blk_start = (offset > b_start) ? (offset - b_start) : 0;
            size_t in_blk_end   = (end_pos < b_end) ? (end_pos - b_start) : s_block_size;
            size_t copy_len     = in_blk_end - in_blk_start;
            size_t buf_off      = (b_start + in_blk_start) - offset;

            memcpy(blk + in_blk_start, ((const uint8_t*)buf) + buf_off, copy_len);
            ext2_write_block(node.i_block[b], blk);
            kfree64(blk);
        }
    }

    if (end_pos > node.i_size) {
        node.i_size = end_pos;
    }

    ext2_write_inode(ino, &node);
    ext2_64_sync();
    return (int)count;
}

int ext2_64_unlink(const char* path) {
    if (!s_mounted || !path) return -1;

    uint32_t parent_ino = 0;
    char filename[64];
    uint32_t target_ino = ext2_resolve_path(path, &parent_ino, filename);
    if (target_ino == 0 || parent_ino == 0) return -1;

    ext2_inode_t target;
    if (ext2_read_inode(target_ino, &target) != 0) return -1;

    /* Free target blocks */
    for (int b = 0; b < 12; b++) {
        if (target.i_block[b] != 0) {
            ext2_free_block(target.i_block[b]);
            target.i_block[b] = 0;
        }
    }
    ext2_free_inode(target_ino);

    if (target.i_mode & EXT2_S_IFDIR) {
        uint32_t group = (target_ino - 1) / s_sb.s_inodes_per_group;
        if (group < s_bgd_count && s_bgd_table[group].bg_used_dirs_count > 0) {
            s_bgd_table[group].bg_used_dirs_count--;
        }
    }

    /* Remove entry from parent directory */
    ext2_inode_t parent;
    if (ext2_read_inode(parent_ino, &parent) != 0) return -1;

    if (target.i_mode & EXT2_S_IFDIR) {
        if (parent.i_links_count > 2) {
            parent.i_links_count--;
            ext2_write_inode(parent_ino, &parent);
        }
    }

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    size_t name_len = strlen(filename);
    for (int b = 0; b < 12; b++) {
        uint32_t blk_num = parent.i_block[b];
        if (blk_num == 0) break;

        if (ext2_read_block(blk_num, blk) != BLOCK_OK) continue;

        uint32_t offset = 0;
        ext2_dir_entry_t* prev = NULL;

        while (offset < s_block_size) {
            ext2_dir_entry_t* entry = (ext2_dir_entry_t*)(blk + offset);
            if (entry->rec_len == 0) break;

            if (entry->inode == target_ino && entry->name_len == name_len &&
                strncmp(entry->name, filename, name_len) == 0) {
                if (prev) {
                    prev->rec_len += entry->rec_len;
                } else {
                    entry->inode = 0; /* Mark unused */
                }
                ext2_write_block(blk_num, blk);
                kfree64(blk);
                ext2_64_sync();
                return 0;
            }

            prev = entry;
            offset += entry->rec_len;
        }
    }

    kfree64(blk);
    return -1;
}

int ext2_64_mkdir(const char* path) {
    if (!s_mounted || !path) return -1;

    uint32_t parent_ino = 0;
    char dirname[64];
    uint32_t existing = ext2_resolve_path(path, &parent_ino, dirname);
    if (existing > 0 || parent_ino == 0 || dirname[0] == '\0') return -1;

    uint32_t new_ino = ext2_alloc_inode();
    if (new_ino == 0) return -1;

    uint32_t dir_blk = ext2_alloc_block();
    if (dir_blk == 0) {
        ext2_free_inode(new_ino);
        return -1;
    }

    /* Initialize directory with . and .. */
    uint8_t* blk = (uint8_t*)kzalloc64(s_block_size);
    if (!blk) {
        ext2_free_block(dir_blk);
        ext2_free_inode(new_ino);
        return -1;
    }

    ext2_dir_entry_t* dot = (ext2_dir_entry_t*)blk;
    dot->inode     = new_ino;
    dot->rec_len   = 12;
    dot->name_len  = 1;
    dot->file_type = EXT2_FT_DIR;
    dot->name[0]   = '.';

    ext2_dir_entry_t* dotdot = (ext2_dir_entry_t*)(blk + 12);
    dotdot->inode     = parent_ino;
    dotdot->rec_len   = s_block_size - 12;
    dotdot->name_len  = 2;
    dotdot->file_type = EXT2_FT_DIR;
    dotdot->name[0]   = '.';
    dotdot->name[1]   = '.';

    ext2_write_block(dir_blk, blk);
    kfree64(blk);

    ext2_inode_t node;
    memset(&node, 0, sizeof(node));
    node.i_mode        = EXT2_S_IFDIR | 0755;
    node.i_links_count = 2;
    node.i_size        = s_block_size;
    node.i_blocks      = s_block_size / 512;
    node.i_block[0]    = dir_blk;
    ext2_write_inode(new_ino, &node);

    ext2_add_dir_entry(parent_ino, new_ino, dirname, EXT2_FT_DIR);

    /* Increment parent links_count and update group directory count */
    ext2_inode_t parent;
    if (ext2_read_inode(parent_ino, &parent) == 0) {
        parent.i_links_count++;
        ext2_write_inode(parent_ino, &parent);
    }
    uint32_t group = (new_ino - 1) / s_sb.s_inodes_per_group;
    if (group < s_bgd_count) {
        s_bgd_table[group].bg_used_dirs_count++;
    }

    ext2_64_sync();
    return 0;
}

int ext2_64_readdir(const char* path, char names[][64], int max_entries) {
    if (!s_mounted || !path || max_entries <= 0) return -1;

    uint32_t ino = ext2_resolve_path(path, NULL, NULL);
    if (ino == 0) return -1;

    ext2_inode_t dir;
    if (ext2_read_inode(ino, &dir) != 0) return -1;
    if (!(dir.i_mode & EXT2_S_IFDIR)) return -2;

    uint8_t* blk = (uint8_t*)kmalloc64(s_block_size);
    if (!blk) return -1;

    int count = 0;
    for (int b = 0; b < 12 && count < max_entries; b++) {
        uint32_t blk_num = dir.i_block[b];
        if (blk_num == 0) break;

        if (ext2_read_block(blk_num, blk) != BLOCK_OK) continue;

        uint32_t offset = 0;
        while (offset < s_block_size && count < max_entries) {
            ext2_dir_entry_t* entry = (ext2_dir_entry_t*)(blk + offset);
            if (entry->rec_len == 0) break;

            if (entry->inode != 0 && entry->name_len > 0) {
                size_t len = entry->name_len;
                if (len > 63) len = 63;
                memcpy(names[count], entry->name, len);
                names[count][len] = '\0';
                count++;
            }
            offset += entry->rec_len;
        }
    }

    kfree64(blk);
    return count;
}

int ext2_64_stat(const char* path, size_t* out_size, bool* out_is_dir) {
    if (!s_mounted || !path) return -1;

    uint32_t ino = ext2_resolve_path(path, NULL, NULL);
    if (ino == 0) return -1;

    ext2_inode_t node;
    if (ext2_read_inode(ino, &node) != 0) return -1;

    if (out_size) *out_size = node.i_size;
    if (out_is_dir) *out_is_dir = (node.i_mode & EXT2_S_IFDIR) != 0;
    return 0;
}
