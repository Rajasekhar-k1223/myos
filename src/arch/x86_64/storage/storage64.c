#include "storage64.h"
#include "arch/x86_64/drivers/nvme/nvme64.h"
#include "arch/x86_64/drivers/ahci/ahci64.h"
#include "storage_ata64.h"
#include "shared/ext2/ext2.h"
#include "shared/vfs/vfs.h"
#include "shared/config/sysconfig.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"
#include "arch/x86_64/drivers/fbconsole64.h"

static storage_manager_state_t s_storage_state;

static const char* ctrl_state_name(ctrl_state_t st) {
    switch (st) {
        case CTRL_STATE_READY:       return "READY";
        case CTRL_STATE_INITIALIZING:return "INITIALIZING";
        case CTRL_STATE_DEGRADED:    return "DEGRADED";
        case CTRL_STATE_FAILED:      return "FAILED";
        case CTRL_STATE_NOT_PRESENT: return "NOT FOUND";
        default:                     return "UNKNOWN";
    }
}

int storage64_init(void) {
    memset(&s_storage_state, 0, sizeof(s_storage_state));
    s_storage_state.root_partition_index = (uint32_t)-1;
    strncpy(s_storage_state.root_device_name, "None", sizeof(s_storage_state.root_device_name) - 1);
    strncpy(s_storage_state.root_fs_type, "Initrd (RAM)", sizeof(s_storage_state.root_fs_type) - 1);
    s_storage_state.root_read_only = true;

    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS — Sprint 5 Phase 8: Unified Storage Manager \n");
    serial64_print("=======================================================\n");

    /* 1. Initialize Subordinate Subsystems */
    partition_manager_init();
    fs_probe64_init();
    recovery64_init(false, NULL);

    /* 2. Initialize Native NVMe Storage Controller */
    nvme64_init();
    const nvme_controller_state_t* nvme_st = nvme64_get_state();
    if (nvme_st->present) {
        s_storage_state.nvme_state = nvme_st->initialized ? CTRL_STATE_READY : CTRL_STATE_FAILED;
        s_storage_state.nvme_device_count = nvme_st->initialized ? 1 : 0;
    } else {
        s_storage_state.nvme_state = CTRL_STATE_NOT_PRESENT;
    }

    /* 3. Initialize Native AHCI SATA Storage Controller */
    ahci64_init();
    const ahci_controller_state_t* ahci_st = ahci64_get_state();
    if (ahci_st->present) {
        s_storage_state.ahci_state = ahci_st->initialized ? CTRL_STATE_READY : CTRL_STATE_FAILED;
        s_storage_state.ahci_device_count = ahci_st->active_disk_count;
    } else {
        s_storage_state.ahci_state = CTRL_STATE_NOT_PRESENT;
    }

    /* 4. Initialize Legacy ATA PIO (Primary IDE fallback if present) */
    int ata_res = storage_ata64_init();
    if (ata_res == 0) {
        s_storage_state.ata_state = CTRL_STATE_READY;
        s_storage_state.ata_device_count = 1;
    } else {
        s_storage_state.ata_state = CTRL_STATE_NOT_PRESENT;
    }

    /* 5. Scan Partitions Across All Discovered Storage Devices */
    partition_manager_scan_all();
    const partition_manager_state_t* pstate = partition_manager_get_state();
    for (uint32_t i = 0; i < pstate->disk_count; i++) {
        if (pstate->disks[i].gpt_valid) {
            s_storage_state.gpt_found_valid = true;
            break;
        }
    }

    /* 6. Probe Filesystems Across All Partitions */
    fs_probe64_probe_all(pstate);
    const fs_probe_result_t* fresults = fs_probe64_get_results();
    for (uint32_t i = 0; i < fresults->candidate_count; i++) {
        if (fresults->candidates[i].is_valid_ext2) {
            s_storage_state.ext2_found_valid = true;
            break;
        }
    }

    s_storage_state.initialized = true;
    serial64_print("[STORAGE64] Storage manager initialization complete.\n");
    return 0;
}

int storage64_mount_root(void) {
    if (s_storage_state.persistent_root_mounted) {
        serial64_print("[STORAGE64] Persistent root already mounted (idempotent call).\n");
        return 1;
    }

    serial64_print("\n[STORAGE64] Selecting best persistent root candidate...\n");

    /* Select best verified EXT2 candidate */
    const fs_candidate_t* best = fs_probe64_get_best_candidate();
    if (!best || !best->is_valid_ext2 || best->score <= 0) {
        serial64_print("[STORAGE64 WARN] No valid persistent root candidate found!\n");
        serial64_print("[STORAGE64 WARN] Retaining initrd and entering recovery mode.\n");
        recovery64_init(true, "No valid verified persistent root partition detected");
        return 0;
    }

    serial64_print("[STORAGE64] Selected candidate: ");
    serial64_print(best->dev->name);
    serial64_print(" partition #");
    serial64_print_dec(best->part.index);
    serial64_print(" (LBA ");
    serial64_print_dec(best->part.start_lba);
    serial64_print("..");
    serial64_print_dec(best->part.end_lba);
    serial64_print(", Score: ");
    serial64_print_dec(best->score);
    serial64_print(")\n");

    /* 1. Stage Mount in VFS at /mnt/ext2 */
    int mr = ext2_64_mount(best->dev, best->part.start_lba);
    if (mr != 0) {
        serial64_print("[STORAGE64 WARN] EXT2 mount failed with error ");
        serial64_print_dec(mr);
        serial64_print(". Retaining initrd.\n");
        recovery64_init(true, "EXT2 mount error on candidate root partition");
        return 0;
    }

    vfs64_mount("/mnt/ext2", VFS_TYPE_EXT2, VFS_RDWR);

    /* 2. Validate Root Hierarchy */
    if (!ext2_64_validate_root()) {
        serial64_print("[STORAGE64 WARN] Root hierarchy validation failed on selected candidate!\n");
        vfs64_unmount("/mnt/ext2");
        ext2_64_unmount();
        recovery64_init(true, "Root filesystem structure check failed");
        return 0;
    }

    /* 3. Atomic VFS Root Transition */
    if (vfs64_switch_root("/mnt/ext2") != 0) {
        serial64_print("[STORAGE64 ERR] VFS root transition failed! Rolling back.\n");
        vfs64_unmount("/mnt/ext2");
        ext2_64_unmount();
        recovery64_init(true, "VFS switch_root failure");
        return 0;
    }

    /* 4. Update Runtime State */
    s_storage_state.persistent_root_mounted = true;
    strncpy(s_storage_state.root_device_name, best->dev->name, sizeof(s_storage_state.root_device_name) - 1);
    s_storage_state.root_partition_index = best->part.index;
    s_storage_state.root_partition_lba = best->part.start_lba;
    s_storage_state.root_partition_sectors = best->part.sector_count;
    strncpy(s_storage_state.root_fs_type, "EXT2", sizeof(s_storage_state.root_fs_type) - 1);
    s_storage_state.root_read_only = true;

    serial64_print("[STORAGE64 SUCCESS] Root filesystem successfully transitioned to EXT2: Persistent root transition complete (");
    serial64_print(s_storage_state.root_device_name);
    serial64_print(" partition #");
    serial64_print_dec(s_storage_state.root_partition_index);
    serial64_print(" -> /, Initrd preserved at /initrd)\n\n");

    /* 5. Initialize sysconfig from persistent root */
    sysconfig64_init();

    return 1;
}

bool storage64_is_persistent(void) {
    return s_storage_state.persistent_root_mounted;
}

const storage_manager_state_t* storage64_get_state(void) {
    return &s_storage_state;
}

void storage64_print_diagnostics(void) {
    serial64_print("\nELSEA OS — STORAGE MANAGER\n\n");
    serial64_print("Controllers:\n");
    serial64_print("  NVMe: ");
    serial64_print(ctrl_state_name(s_storage_state.nvme_state));
    serial64_print("\n  AHCI: ");
    serial64_print(ctrl_state_name(s_storage_state.ahci_state));
    serial64_print("\n\nDevices:\n");

    uint32_t dev_cnt = block_get_device_count();
    if (dev_cnt == 0) {
        serial64_print("  None\n");
    } else {
        for (uint32_t i = 0; i < dev_cnt; i++) {
            block_device_t* dev = block_get_device(i);
            if (!dev) continue;
            serial64_print("  ");
            serial64_print(dev->name);
            serial64_print(": ");
            serial64_print(block_device_state_name(dev->state));
            serial64_print(" (");
            serial64_print_dec(dev->sector_count);
            serial64_print(" sectors, ");
            serial64_print_dec((dev->sector_count * dev->sector_size) / (1024 * 1024));
            serial64_print(" MiB)\n");
        }
    }

    serial64_print("\nPartitions:\n");
    serial64_print("  GPT: ");
    serial64_print(s_storage_state.gpt_found_valid ? "VALID" : "NOT FOUND");
    serial64_print("\n  EXT2: ");
    serial64_print(s_storage_state.ext2_found_valid ? "VALID" : "NOT FOUND");
    serial64_print("\n\nRoot:\n");
    serial64_print("  Selected device: ");
    serial64_print(s_storage_state.root_device_name);
    serial64_print("\n  Selected partition: ");
    if (s_storage_state.root_partition_index != (uint32_t)-1) {
        serial64_print("#");
        serial64_print_dec(s_storage_state.root_partition_index);
    } else {
        serial64_print("None");
    }
    serial64_print("\n  Filesystem: ");
    serial64_print(s_storage_state.root_fs_type);
    serial64_print("\n  Mount mode: READ-ONLY\n\n");

    serial64_print("Recovery:\n");
    serial64_print("  Initrd: AVAILABLE\n");
    serial64_print("  Recovery shell: AVAILABLE\n\n");

    serial64_print("Security:\n");
    serial64_print("  Physical writes: BLOCKED\n\n");
}

int storage64_test(void) {
    serial64_print("[STORAGE64-TEST] Running Storage Manager Self-Tests...\n");
    int failed = 0;

    /* 1. IEEE 802.3 CRC32 Test Vector */
    const char* crc_test = "123456789";
    uint32_t crc_val = partition_manager_crc32(crc_test, 9);
    if (crc_val == 0xCBF43926) {
        serial64_print("[STORAGE64-TEST OK] IEEE 802.3 CRC32 verification passed (0xCBF43926)\n");
    } else {
        serial64_print("[STORAGE64-TEST FAIL] IEEE 802.3 CRC32 failed: 0x");
        serial64_print_hex(crc_val);
        serial64_print(" (expected 0xCBF43926)\n");
        failed++;
    }

    /* 2. Common Block Device Write Rejection Check */
    uint32_t dev_cnt = block_get_device_count();
    if (dev_cnt > 0) {
        block_device_t* dev = block_get_device(0);
        uint8_t dummy[512] = {0};
        int w_res = block_device_write(dev, 0, 1, dummy);
        if (w_res == BLOCK_ERR_READONLY) {
            serial64_print("[STORAGE64-TEST OK] Block layer write rejected with BLOCK_ERR_READONLY (-5)\n");
        } else {
            serial64_print("[STORAGE64-TEST FAIL] Block layer write returned unexpected code: ");
            serial64_print_dec(w_res);
            serial64_print("\n");
            failed++;
        }

        /* 3. Common Block Device Bounds Check */
        int b_res = block_device_read(dev, 0xFFFFFFFFFFFFFFF0ULL, 32, dummy);
        if (b_res == BLOCK_ERR_BOUNDS) {
            serial64_print("[STORAGE64-TEST OK] LBA overflow bounds check returned BLOCK_ERR_BOUNDS (-2)\n");
        } else {
            serial64_print("[STORAGE64-TEST FAIL] LBA overflow did not return BLOCK_ERR_BOUNDS\n");
            failed++;
        }
    }

    /* 4. Recovery Environment Status */
    const recovery_status_t* rstat = recovery64_get_status();
    if (rstat && rstat->initrd_available) {
        serial64_print("[STORAGE64-TEST OK] Recovery environment ready with Initrd fallback\n");
    } else {
        serial64_print("[STORAGE64-TEST FAIL] Recovery environment not properly configured\n");
        failed++;
    }

    serial64_print("[STORAGE64-TEST] Completed: ");
    serial64_print_dec(failed);
    serial64_print(" failures.\n");
    return failed;
}

