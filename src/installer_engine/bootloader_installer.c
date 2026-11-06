#include "bootloader_installer.h"
#include "bootloader_payload.h"
#include "installer_engine.h"
#include "string.h"
#include "stdio.h"

int bootloader_installer_init(void) {
    return STORAGE_OK;
}

int bootloader_installer_write_stage1(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;
    if (dev->status != STORAGE_STATUS_ONLINE) return STORAGE_ERR_OFFLINE;
    if (!dev->can_write) return STORAGE_ERR_NOSUPPORT;

    /* Read existing sector 0 to preserve partition table */
    uint8_t mbr_sec[512];
    int res = storage_read(dev, 0, 1, mbr_sec);
    if (res != STORAGE_OK) {
        installer_log("[BOOT ERR] Failed reading LBA 0 on %s: %d", dev->name, res);
        return res;
    }

    /* Verify existing partition table signature AA55 */
    uint16_t sig = *(uint16_t*)(mbr_sec + 510);
    if (sig != 0xAA55) {
        installer_log("[BOOT ERR] Invalid partition table signature on LBA 0 (0x%04X)", sig);
        return STORAGE_ERR_INVALID;
    }

    /* Copy stage 1 MBR code into bytes 0..445, keeping partition table and signature intact */
    memcpy(mbr_sec, g_grub_boot_mbr, BOOTLOADER_STAGE1_BYTES);
    mbr_sec[510] = 0x55;
    mbr_sec[511] = 0xAA;

    res = storage_write(dev, 0, 1, mbr_sec);
    if (res != STORAGE_OK) {
        installer_log("[BOOT ERR] Failed writing stage1 to LBA 0 on %s: %d", dev->name, res);
        return res;
    }

    storage_flush(dev);
    installer_log("[BOOT] Wrote GRUB stage1 bootstrap code to LBA 0 (partition table preserved).");
    return STORAGE_OK;
}

int bootloader_installer_write_core_step(storage_device_t* dev, int step_idx, int* out_total_steps) {
    if (!dev) return STORAGE_ERR_INVALID;
    uint32_t total_sec = (uint32_t)g_grub_core_img_sectors;
    uint32_t chunk_sec = BOOTLOADER_CORE_CHUNK_SEC;
    int total_steps    = (int)((total_sec + chunk_sec - 1) / chunk_sec);

    if (out_total_steps) *out_total_steps = total_steps;
    if (step_idx < 0 || step_idx >= total_steps) return STORAGE_ERR_INVALID;

    uint32_t sec_offset = (uint32_t)step_idx * chunk_sec;
    uint32_t this_count = chunk_sec;
    if (sec_offset + this_count > total_sec) {
        this_count = total_sec - sec_offset;
    }

    uint64_t target_lba = 1 + (uint64_t)sec_offset;
    const uint8_t* src  = g_grub_core_img + (sec_offset * 512);

    int res = storage_write(dev, target_lba, this_count, src);
    if (res != STORAGE_OK) {
        installer_log("[BOOT ERR] Failed writing core image chunk %d at LBA %llu: %d",
                      step_idx, target_lba, res);
        return res;
    }

    installer_log("[BOOT] Wrote GRUB core image chunk %d/%d (sectors %llu..%llu, %u KB written)",
                  step_idx + 1, total_steps,
                  target_lba, target_lba + this_count - 1,
                  (uint32_t)((sec_offset + this_count) * 512) / 1024);

    if (step_idx == total_steps - 1) {
        storage_flush(dev);
    }

    return STORAGE_OK;
}

int bootloader_installer_verify(storage_device_t* dev) {
    if (!dev) return STORAGE_ERR_INVALID;

    /* 1. Verify MBR sector */
    uint8_t mbr_sec[512];
    int res = storage_read(dev, 0, 1, mbr_sec);
    if (res != STORAGE_OK) {
        installer_log("[BOOT ERR] Verification: Failed reading LBA 0: %d", res);
        return res;
    }

    uint16_t sig = *(uint16_t*)(mbr_sec + 510);
    if (sig != 0xAA55) {
        installer_log("[BOOT ERR] Verification: Invalid MBR signature 0x%04X", sig);
        return -501;
    }

    if (memcmp(mbr_sec, g_grub_boot_mbr, BOOTLOADER_STAGE1_BYTES) != 0) {
        installer_log("[BOOT ERR] Verification: MBR bootstrap code mismatch");
        return -502;
    }

    /* 2. Verify first sector of core image at LBA 1 (diskboot.img) */
    uint8_t core_sec[512];
    res = storage_read(dev, 1, 1, core_sec);
    if (res != STORAGE_OK) {
        installer_log("[BOOT ERR] Verification: Failed reading LBA 1: %d", res);
        return res;
    }

    if (memcmp(core_sec, g_grub_core_img, 512) != 0) {
        installer_log("[BOOT ERR] Verification: Core image header mismatch at LBA 1");
        return -503;
    }

    installer_log("[BOOT OK] GRUB BIOS Stage 1 (MBR) and Core Image (%u KB) verified!",
                  (uint32_t)g_grub_core_img_len / 1024);
    return STORAGE_OK;
}
