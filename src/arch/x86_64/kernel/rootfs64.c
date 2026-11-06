#include "rootfs64.h"
#include "shared/block/block_device.h"
#include "shared/ext2/ext2.h"
#include "shared/vfs/vfs.h"
#include "shared/config/sysconfig.h"
#include "arch/x86_64/storage/partition64.h"
#include "arch/x86_64/drivers/serial64.h"

static bool s_persistent_active = false;

bool rootfs64_is_persistent(void) {
    return s_persistent_active;
}

int rootfs64_init_persistent(void) {
    if (s_persistent_active) {
        serial64_print("[ROOTFS64] Persistent root already active (idempotent call acknowledged).\n");
        return 1;
    }

    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – 64-Bit Persistent Root Transition Engine   \n");
    serial64_print("=======================================================\n");

    /* 1. Discover target storage device */
    block_device_t* dev = block_get_device(0);
    if (!dev) {
        serial64_print("[ROOTFS64] No persistent block device detected.\n");
        serial64_print("[ROOTFS64] Retaining initial RAM disk (initrd) environment.\n\n");
        return 0;
    }

    serial64_print("[ROOTFS64] Probing storage device: ");
    serial64_print(dev->name);
    serial64_print(" (");
    serial64_print_dec(dev->sector_count);
    serial64_print(" sectors, ");
    serial64_print_dec((dev->sector_count * dev->sector_size) / (1024 * 1024));
    serial64_print(" MiB)\n");

    /* 2. Inspect partition table */
    partition64_table_t part_table;
    int err = partition64_inspect(dev, &part_table);
    if (err != BLOCK_OK || part_table.count == 0) {
        serial64_print("[ROOTFS64] Failed to read partition table from ");
        serial64_print(dev->name);
        serial64_print(". Retaining initrd.\n\n");
        return 0;
    }

    if (part_table.root_part_index < 0) {
        serial64_print("[ROOTFS64] No Linux native/EXT2 partition found on ");
        serial64_print(dev->name);
        serial64_print(". Retaining initrd.\n\n");
        return 0;
    }

    partition64_entry_t* root_part = &part_table.entries[part_table.root_part_index];

    /* Bounds check */
    if (root_part->start_lba >= dev->sector_count ||
        root_part->end_lba >= dev->sector_count ||
        root_part->sector_count == 0) {
        serial64_print("[ROOTFS64 WARN] Target partition geometry overflows disk capacity!\n");
        serial64_print("[ROOTFS64 WARN] Retaining initrd environment.\n\n");
        return 0;
    }

    serial64_print("[ROOTFS64] Found target EXT2 partition #");
    serial64_print_dec(root_part->index);
    serial64_print(" at LBA ");
    serial64_print_dec(root_part->start_lba);
    serial64_print("..");
    serial64_print_dec(root_part->end_lba);
    serial64_print(" (");
    serial64_print_dec((root_part->sector_count * 512) / (1024 * 1024));
    serial64_print(" MiB)\n");

    /* 3. Mount EXT2 filesystem at staging point */
    int mr = ext2_64_mount(dev, root_part->start_lba);
    if (mr != 0) {
        serial64_print("[ROOTFS64 WARN] EXT2 mount failed with error ");
        serial64_print_dec(mr);
        serial64_print(". Retaining initrd recovery mode.\n\n");
        return 0;
    }

    /* Mount staging mount in VFS */
    vfs64_mount("/mnt/ext2", VFS_TYPE_EXT2, VFS_RDWR);

    /* 4. Validate root filesystem contents */
    serial64_print("[ROOTFS64] Validating persistent root hierarchy...\n");
    if (!ext2_64_validate_root()) {
        serial64_print("[ROOTFS64 WARN] Root filesystem hierarchy validation failed!\n");
        serial64_print("[ROOTFS64 WARN] Rolling back staging mount and retaining initrd.\n\n");
        vfs64_unmount("/mnt/ext2");
        ext2_64_unmount();
        return 0;
    }
    serial64_print("[ROOTFS64 OK] Root filesystem hierarchy verified.\n");

    /* 5. Switch VFS root from initrd to EXT2 */
    if (vfs64_switch_root("/mnt/ext2") != 0) {
        serial64_print("[ROOTFS64 ERR] Root transition failed! Rolling back.\n\n");
        vfs64_unmount("/mnt/ext2");
        ext2_64_unmount();
        return 0;
    }

    s_persistent_active = true;
    serial64_print("[ROOTFS64 SUCCESS] Root filesystem successfully transitioned to EXT2 (sda");
    serial64_print_dec(root_part->index + 1);
    serial64_print(")!\n");

    /* 6. Load configuration */
    sysconfig64_init();

    return 1;
}

