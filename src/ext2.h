#ifndef EXT2_H
#define EXT2_H

#include <stdint.h>
#include <stddef.h>

#define EXT2_SUPER_MAGIC 0xEF53

#define EXT3_FEATURE_COMPAT_HAS_JOURNAL 0x0004

typedef struct {
    uint32_t s_inodes_count;
    uint32_t s_blocks_count;
    uint32_t s_r_blocks_count;
    uint32_t s_free_blocks_count;
    uint32_t s_free_inodes_count;
    uint32_t s_first_data_block;
    uint32_t s_log_block_size;
    uint32_t s_log_frag_size;
    uint32_t s_blocks_per_group;
    uint32_t s_frags_per_group;
    uint32_t s_inodes_per_group;
    uint32_t s_mtime;
    uint32_t s_wtime;
    uint16_t s_mnt_count;
    uint16_t s_max_mnt_count;
    uint16_t s_magic;
    uint16_t s_state;
    uint16_t s_errors;
    uint16_t s_minor_rev_level;
    uint32_t s_lastcheck;
    uint32_t s_checkinterval;
    uint32_t s_creator_os;
    uint32_t s_rev_level;
    uint16_t s_def_resuid;
    uint16_t s_def_resgid;
    
    // EXT2_DYNAMIC_REV Specific
    uint32_t s_first_ino;
    uint16_t s_inode_size;
    uint16_t s_block_group_nr;
    uint32_t s_feature_compat;
    uint32_t s_feature_incompat;
    uint32_t s_feature_ro_compat;
    uint8_t  s_uuid[16];
    uint8_t  s_volume_name[16];
    uint8_t  s_last_mounted[64];
    uint32_t s_algo_bitmap;

    /* EXT3/4 prealloc and journaling */
    uint8_t  s_prealloc_blocks;
    uint8_t  s_prealloc_dir_blocks;
    uint16_t s_padding1;
    uint8_t  s_journal_uuid[16];
    uint32_t s_journal_inum;
    uint32_t s_journal_dev;
    uint32_t s_last_orphan;
} __attribute__((packed)) ext2_superblock_t;

typedef struct {
    uint32_t bg_block_bitmap;
    uint32_t bg_inode_bitmap;
    uint32_t bg_inode_table;
    uint16_t bg_free_blocks_count;
    uint16_t bg_free_inodes_count;
    uint16_t bg_used_dirs_count;
    uint16_t bg_pad;
    uint32_t bg_reserved[3];
} __attribute__((packed)) ext2_bgd_t;

typedef struct {
    uint16_t i_mode;
    uint16_t i_uid;
    uint32_t i_size;
    uint32_t i_atime;
    uint32_t i_ctime;
    uint32_t i_mtime;
    uint32_t i_dtime;
    uint16_t i_gid;
    uint16_t i_links_count;
    uint32_t i_blocks;
    uint32_t i_flags;
    uint32_t i_osd1;
    uint32_t i_block[15];
    uint32_t i_generation;
    uint32_t i_file_acl;
    uint32_t i_dir_acl;
    uint32_t i_faddr;
    uint32_t i_osd2[3];
} __attribute__((packed)) ext2_inode_t;

typedef struct {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t  name_len;
    uint8_t  file_type;
    char     name[];
} __attribute__((packed)) ext2_dir_entry_t;

#define EXT2_S_IFSOCK 0xC000
#define EXT2_S_IFLNK  0xA000
#define EXT2_S_IFREG  0x8000
#define EXT2_S_IFBLK  0x6000
#define EXT2_S_IFDIR  0x4000
#define EXT2_S_IFCHR  0x2000
#define EXT2_S_IFIFO  0x1000

#define EXT2_FT_UNKNOWN  0
#define EXT2_FT_REG_FILE 1
#define EXT2_FT_DIR      2
#define EXT2_FT_CHRDEV   3
#define EXT2_FT_BLKDEV   4
#define EXT2_FT_FIFO     5
#define EXT2_FT_SOCK     6
#define EXT2_FT_SYMLINK  7

struct storage_device;

/* Core EXT2 Management */
void ext2_init(void);
int  ext2_mount_device(struct storage_device* dev, uint32_t start_lba);
int  ext2_is_mounted(void);
int  ext2_get_stats(uint32_t* free_blocks, uint32_t* total_blocks, uint32_t* free_inodes);
int  ext2_sync(void);
int  ext2_validate_root(void);

/* Path-Aware File & Directory Operations */
int  ext2_lookup(const char* path, uint32_t* out_ino, ext2_inode_t* out_inode);
int  ext2_read_file(const char* path, uint8_t* buf, uint32_t max_len);
int  ext2_write_file(const char* path, const uint8_t* buf, uint32_t len);
int  ext2_create_file(const char* path, const uint8_t* buf, uint32_t len);
int  ext2_delete_file(const char* path);
int  ext2_mkdir(const char* path, uint16_t mode);
int  ext2_ls_dir(const char* path, char names[][64], int max_entries);
int  ext2_ls(char names[][13], int max_entries); /* legacy wrapper */
int  ext2_chmod(const char* path, uint16_t mode);
int  ext2_chown(const char* path, uint16_t uid, uint16_t gid);

/* Journal API */
void ext2_journal_init(void);
void ext2_journal_replay(void);
int  ext2_journal_start_transaction(void);
int  ext2_journal_commit_transaction(void);
void ext2_journal_log_block(uint32_t block_no, const uint8_t* data);

#endif
