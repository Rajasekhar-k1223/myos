#include "partition_manager.h"
#include "installer_engine.h"
#include "string.h"
#include "stdio.h"

static void lba_to_chs(uint32_t lba, uint8_t* out_h, uint8_t* out_s, uint8_t* out_c) {
    uint32_t sectors_per_track = 63;
    uint32_t heads = 255;
    uint32_t cyl = lba / (sectors_per_track * heads);
    uint32_t rem = lba % (sectors_per_track * heads);
    uint32_t head = rem / sectors_per_track;
    uint32_t sec = (rem % sectors_per_track) + 1;

    if (cyl > 1023) {
        cyl = 1023;
        head = 254;
        sec = 63;
    }

    *out_h = (uint8_t)head;
    *out_s = (uint8_t)((sec & 0x3F) | ((cyl >> 2) & 0xC0));
    *out_c = (uint8_t)(cyl & 0xFF);
}

int partition_manager_create_plan(storage_device_t* dev, partition_plan_t* out_plan) {
    if (!dev || !out_plan) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (dev->sector_size != 512) return STORAGE_ERR_INVALID;
    if (dev->sector_count < MBR_MIN_SECTOR_COUNT) return STORAGE_ERR_INVALID;

    memset(out_plan, 0, sizeof(*out_plan));
    out_plan->start_lba = MBR_DEFAULT_START_LBA; /* 2048 (1 MB alignment) */

    uint64_t available = dev->sector_count - out_plan->start_lba;
    if (available > 0xFFFFFFFFULL) {
        available = 0xFFFFFFFFULL;
    }

    out_plan->sector_count = (uint32_t)available;
    out_plan->type_code = PART_TYPE_LINUX_NATIVE; /* 0x83 */
    out_plan->bootable = MBR_PARTITION_BOOTABLE; /* 0x80 */
    out_plan->size_bytes = (uint64_t)out_plan->sector_count * dev->sector_size;
    out_plan->size_mb = (uint32_t)(out_plan->size_bytes / (1024 * 1024));

    /* Safety checks */
    if (out_plan->start_lba >= dev->sector_count) return STORAGE_ERR_BOUNDS;
    if ((uint64_t)out_plan->start_lba + out_plan->sector_count > dev->sector_count) return STORAGE_ERR_BOUNDS;

    return STORAGE_OK;
}

int partition_manager_write_mbr(storage_device_t* dev, const partition_plan_t* plan) {
    if (!dev || !plan) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (!dev->can_write) return STORAGE_ERR_READONLY;
    if (plan->sector_count == 0) return STORAGE_ERR_INVALID;

    uint8_t mbr[512];
    memset(mbr, 0, sizeof(mbr));

    /* Read existing LBA 0 to preserve existing bootloader code if present */
    int rres = storage_read(dev, 0, 1, mbr);
    if (rres != STORAGE_OK) {
        memset(mbr, 0, sizeof(mbr));
    }

    /* If bytes 0..445 are all zero, write a safe dummy BIOS stub */
    int has_code = 0;
    for (int i = 0; i < 446; i++) {
        if (mbr[i] != 0) {
            has_code = 1;
            break;
        }
    }
    if (!has_code) {
        /* Safe BIOS stub: cli; hlt; jmp $-2 */
        mbr[0] = 0xFA;
        mbr[1] = 0xF4;
        mbr[2] = 0xEB;
        mbr[3] = 0xFC;
    }

    /* Clear all 4 partition table entries (64 bytes: 0x1BE to 0x1FD) */
    memset(&mbr[0x1BE], 0, 64);

    /* Construct Partition 1 Entry at 0x1BE */
    uint32_t start_lba = plan->start_lba;
    uint32_t sector_count = plan->sector_count;
    uint32_t end_lba = start_lba + sector_count - 1;

    uint8_t sh, ss, sc;
    uint8_t eh, es, ec;
    lba_to_chs(start_lba, &sh, &ss, &sc);
    lba_to_chs(end_lba, &eh, &es, &ec);

    mbr[0x1BE + 0] = plan->bootable;   /* 0x80 */
    mbr[0x1BE + 1] = sh;
    mbr[0x1BE + 2] = ss;
    mbr[0x1BE + 3] = sc;
    mbr[0x1BE + 4] = plan->type_code;  /* 0x83 */
    mbr[0x1BE + 5] = eh;
    mbr[0x1BE + 6] = es;
    mbr[0x1BE + 7] = ec;

    /* Start LBA (little endian uint32_t) */
    mbr[0x1BE + 8]  = (uint8_t)(start_lba & 0xFF);
    mbr[0x1BE + 9]  = (uint8_t)((start_lba >> 8) & 0xFF);
    mbr[0x1BE + 10] = (uint8_t)((start_lba >> 16) & 0xFF);
    mbr[0x1BE + 11] = (uint8_t)((start_lba >> 24) & 0xFF);

    /* Sector Count (little endian uint32_t) */
    mbr[0x1BE + 12] = (uint8_t)(sector_count & 0xFF);
    mbr[0x1BE + 13] = (uint8_t)((sector_count >> 8) & 0xFF);
    mbr[0x1BE + 14] = (uint8_t)((sector_count >> 16) & 0xFF);
    mbr[0x1BE + 15] = (uint8_t)((sector_count >> 24) & 0xFF);

    /* Partitions 2, 3, 4 remain zeroed */

    /* MBR boot signature 0x55, 0xAA */
    mbr[510] = 0x55;
    mbr[511] = 0xAA;

    /* Write LBA 0 */
    int wres = storage_write(dev, 0, 1, mbr);
    if (wres != STORAGE_OK) {
        installer_log("[PART ERR] Failed writing MBR to LBA 0: %d", wres);
        return wres;
    }

    /* Commit write through hardware cache flush */
    int fres = storage_flush(dev);
    if (fres != STORAGE_OK) {
        installer_log("[PART ERR] Hardware cache flush failed: %d", fres);
        return fres;
    }

    return STORAGE_OK;
}

int partition_manager_verify(storage_device_t* dev, const partition_plan_t* expected_plan, partition_info_t* verified_info) {
    if (!dev || !expected_plan || !verified_info) return STORAGE_ERR_INVALID;

    /* Read back partition table directly from storage device */
    int rres = partition_inspect(dev, verified_info);
    if (rres != STORAGE_OK) {
        installer_log("[PART ERR] Failed reading partition table back: %d", rres);
        return rres;
    }

    if (!verified_info->has_valid_mbr_sig) {
        installer_log("[PART ERR] MBR signature verification failed (0xAA55 missing)");
        return -101;
    }
    if (verified_info->scheme != TABLE_SCHEME_MBR) {
        installer_log("[PART ERR] Table scheme mismatch: expected MBR, got %d", verified_info->scheme);
        return -102;
    }
    if (verified_info->partition_count != 1) {
        installer_log("[PART ERR] Expected 1 partition, found %d", verified_info->partition_count);
        return -103;
    }
    if (verified_info->has_errors) {
        installer_log("[PART ERR] Partition inspection reported layout errors: %s", verified_info->status_summary);
        return -104;
    }

    partition_entry_t* p0 = &verified_info->partitions[0];
    if (p0->is_bootable != 1) {
        installer_log("[PART ERR] Partition 1 bootable flag not set");
        return -105;
    }
    if (p0->type_code != expected_plan->type_code) {
        installer_log("[PART ERR] Partition 1 type mismatch (expected 0x%02X, got 0x%02X)",
                      expected_plan->type_code, p0->type_code);
        return -106;
    }
    if (p0->start_lba != expected_plan->start_lba) {
        installer_log("[PART ERR] Partition 1 start LBA mismatch (expected %u, got %llu)",
                      expected_plan->start_lba, (unsigned long long)p0->start_lba);
        return -107;
    }
    if (p0->sector_count != expected_plan->sector_count) {
        installer_log("[PART ERR] Partition 1 sector count mismatch (expected %u, got %llu)",
                      expected_plan->sector_count, (unsigned long long)p0->sector_count);
        return -108;
    }
    if (p0->out_of_bounds) {
        installer_log("[PART ERR] Partition 1 exceeds device boundaries");
        return -109;
    }
    if (p0->has_overlap) {
        installer_log("[PART ERR] Partition 1 has overlap");
        return -110;
    }

    /* Verify partitions 1, 2, 3 are unused */
    for (int i = 1; i < 4; i++) {
        if (verified_info->partitions[i].is_valid) {
            installer_log("[PART ERR] Partition slot %d is unexpectedly active", i + 1);
            return -111;
        }
    }

    return STORAGE_OK;
}
