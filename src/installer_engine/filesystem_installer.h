#ifndef FILESYSTEM_INSTALLER_H
#define FILESYSTEM_INSTALLER_H

#include <stdint.h>
#include <stddef.h>
#include "storage/storage.h"
#include "ext2.h"

#define EXT2_FORMAT_BLOCK_SIZE     1024U
#define EXT2_FORMAT_BLOCKS_PER_GRP 8192U
#define EXT2_FORMAT_INODES_PER_GRP 512U
#define EXT2_FORMAT_INODE_SIZE     128U

typedef struct {
    uint32_t start_lba;
    uint32_t sector_count;
    uint32_t total_blocks;
    uint32_t total_inodes;
    uint32_t num_groups;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t root_dir_block;
    uint8_t  uuid[16];
    char     volume_name[16];
} ext2_format_params_t;

/* Calculation & Planning */
int filesystem_installer_calc_params(uint32_t start_lba, uint32_t sector_count, ext2_format_params_t* params);

/* Incremental formatting across block groups for non-blocking GUI execution */
/* Total steps = num_groups + 1 (step 0 prepares group 0 & superblock, steps 1..num_groups format groups) */
int filesystem_installer_format_step(storage_device_t* dev, const ext2_format_params_t* params, int step_idx, int* out_total_steps);

/* Read-back & Verification */
int filesystem_installer_verify(storage_device_t* dev, const ext2_format_params_t* expected_params);

/* Filesystem Object Operations */
int filesystem_installer_read_inode(storage_device_t* dev, uint32_t start_lba, uint32_t ino, ext2_inode_t* out_inode);
int filesystem_installer_create_dir(storage_device_t* dev, uint32_t start_lba, uint32_t parent_ino, const char* name, uint32_t* out_ino);
int filesystem_installer_create_file(storage_device_t* dev, uint32_t start_lba, uint32_t parent_ino, const char* name, uint16_t mode, uint32_t* out_ino);
int filesystem_installer_write_file_data(storage_device_t* dev, uint32_t start_lba, uint32_t ino, uint32_t offset, const void* data, uint32_t len);
int filesystem_installer_lookup(storage_device_t* dev, uint32_t start_lba, uint32_t dir_ino, const char* name, uint32_t* out_ino);

#endif /* FILESYSTEM_INSTALLER_H */

