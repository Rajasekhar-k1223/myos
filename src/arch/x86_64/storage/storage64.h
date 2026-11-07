#ifndef ELSEA_ARCH_X86_64_STORAGE64_H
#define ELSEA_ARCH_X86_64_STORAGE64_H

#include "shared/types64.h"
#include "shared/block/block_device.h"
#include "partition_manager64.h"
#include "fs_probe64.h"
#include "recovery64.h"

typedef enum {
    CTRL_STATE_NOT_PRESENT = 0,
    CTRL_STATE_INITIALIZING= 1,
    CTRL_STATE_READY       = 2,
    CTRL_STATE_DEGRADED    = 3,
    CTRL_STATE_FAILED      = 4
} ctrl_state_t;

typedef struct {
    ctrl_state_t nvme_state;
    ctrl_state_t ahci_state;
    ctrl_state_t ata_state;

    uint32_t     nvme_device_count;
    uint32_t     ahci_device_count;
    uint32_t     ata_device_count;

    bool         persistent_root_mounted;
    char         root_device_name[16];
    uint32_t     root_partition_index;
    uint64_t     root_partition_lba;
    uint64_t     root_partition_sectors;
    char         root_fs_type[16];
    bool         root_read_only;

    bool         gpt_found_valid;
    bool         ext2_found_valid;

    bool         initialized;
} storage_manager_state_t;

int                           storage64_init(void);
int                           storage64_mount_root(void);
bool                          storage64_is_persistent(void);
const storage_manager_state_t* storage64_get_state(void);
void                          storage64_print_diagnostics(void);
int                           storage64_test(void);

#endif /* ELSEA_ARCH_X86_64_STORAGE64_H */

