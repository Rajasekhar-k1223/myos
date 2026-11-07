#ifndef ELSEA_ARCH_X86_64_FS_PROBE64_H
#define ELSEA_ARCH_X86_64_FS_PROBE64_H

#include "shared/block/block_device.h"
#include "partition_manager64.h"
#include "shared/ext2/ext2.h"

#define FS_PROBE_MAX_CANDIDATES 16

typedef struct {
    block_device_t*     dev;
    partition64_entry_t part;
    bool                is_valid_ext2;
    uint32_t            block_size;
    uint32_t            inodes_count;
    uint32_t            blocks_count;
    uint32_t            free_blocks_count;
    uint32_t            free_inodes_count;
    char                volume_name[17];
    bool                root_hierarchy_verified;
    int                 score;           /* Ranking score for root selection */
    char                status_msg[64];
} fs_candidate_t;

typedef struct {
    uint32_t       candidate_count;
    fs_candidate_t candidates[FS_PROBE_MAX_CANDIDATES];
    int            best_candidate_index;
} fs_probe_result_t;

int                      fs_probe64_init(void);
int                      fs_probe64_probe_partition(block_device_t* dev, const partition64_entry_t* part, fs_candidate_t* out_cand);
int                      fs_probe64_probe_all(const partition_manager_state_t* part_mgr);
const fs_probe_result_t* fs_probe64_get_results(void);
const fs_candidate_t*    fs_probe64_get_best_candidate(void);

#endif /* ELSEA_ARCH_X86_64_FS_PROBE64_H */

