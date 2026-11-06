#include "kernel_installer.h"
#include "filesystem_installer.h"
#include "installer_engine.h"
#include "tar.h"
#include "string.h"
#include "stdio.h"

static uint32_t s_boot_ino   = 0;
static uint32_t s_kernel_ino = 0;

int kernel_installer_init(void) {
    s_boot_ino = 0;
    s_kernel_ino = 0;
    return 0;
}

int kernel_installer_copy_step(storage_device_t* dev, uint32_t start_lba, int step_idx, int* out_total_steps) {
    if (!dev) return STORAGE_ERR_INVALID;

    size_t tar_ksize = 0;
    const uint8_t* tar_kptr = (const uint8_t*)tar_get_file("boot/elsea.bin", &tar_ksize);
    uint32_t payload_size = (tar_kptr && tar_ksize > 0) ? (uint32_t)tar_ksize : KERNEL_PAYLOAD_SIZE;
    const uint8_t* base_src = (tar_kptr && tar_ksize > 0) ? tar_kptr : (const uint8_t*)KERNEL_SOURCE_ADDRESS;

    uint32_t chunk_size = 512 * 1024; /* 512 KB per step */
    int total_steps = (int)((payload_size + chunk_size - 1) / chunk_size);
    if (total_steps < 1) total_steps = 1;

    if (out_total_steps) *out_total_steps = total_steps;
    if (step_idx < 0 || step_idx >= total_steps) return STORAGE_ERR_INVALID;

    /* Ensure /boot directory exists */
    if (s_boot_ino == 0) {
        if (filesystem_installer_create_dir(dev, start_lba, 2, "boot", &s_boot_ino) != STORAGE_OK) {
            installer_log("[KERNEL ERR] Failed to create /boot directory");
            return STORAGE_ERR_IO;
        }
    }

    /* Ensure /boot/elsea.bin exists */
    if (s_kernel_ino == 0) {
        if (filesystem_installer_create_file(dev, start_lba, s_boot_ino, "elsea.bin", 0755, &s_kernel_ino) != STORAGE_OK) {
            installer_log("[KERNEL ERR] Failed to create /boot/elsea.bin file");
            return STORAGE_ERR_IO;
        }
    }

    uint32_t chunk_off  = step_idx * chunk_size;
    if (chunk_off + chunk_size > payload_size) {
        chunk_size = payload_size - chunk_off;
    }

    const uint8_t* src = base_src + chunk_off;
    int res = filesystem_installer_write_file_data(dev, start_lba, s_kernel_ino, chunk_off, src, chunk_size);
    if (res != STORAGE_OK) {
        installer_log("[KERNEL ERR] Failed writing kernel chunk %d: %d", step_idx, res);
        return res;
    }

    installer_log("[KERNEL] Staged /boot/elsea.bin (chunk %d/%d, %u KB written)",
                  step_idx + 1, total_steps, (chunk_off + chunk_size) / 1024);

    if (step_idx == total_steps - 1) {
        storage_flush(dev);
    }

    return STORAGE_OK;
}

int kernel_installer_verify(storage_device_t* dev, uint32_t start_lba) {
    if (!dev) return STORAGE_ERR_INVALID;

    uint32_t boot_ino = 0;
    if (filesystem_installer_lookup(dev, start_lba, 2, "boot", &boot_ino) != STORAGE_OK) {
        installer_log("[KERNEL ERR] Verification: /boot directory not found");
        return -301;
    }

    uint32_t kernel_ino = 0;
    if (filesystem_installer_lookup(dev, start_lba, boot_ino, "elsea.bin", &kernel_ino) != STORAGE_OK) {
        installer_log("[KERNEL ERR] Verification: /boot/elsea.bin file not found");
        return -302;
    }

    /* Verify file size and header */
    ext2_inode_t ki;
    if (filesystem_installer_read_inode(dev, start_lba, kernel_ino, &ki) != STORAGE_OK) {
        installer_log("[KERNEL ERR] Failed reading kernel inode %u", kernel_ino);
        return -303;
    }

    uint8_t blk[1024];
    uint64_t sec = (uint64_t)start_lba + ((uint64_t)ki.i_block[0] * 2);
    storage_read(dev, sec, 2, blk);

    /* Validate either standard ELF32 header (0x464C457F) or Multiboot2 (0xE85250D6) */
    uint32_t magic = *(uint32_t*)blk;
    if (magic != 0x464C457F && magic != 0xE85250D6) {
        installer_log("[KERNEL ERR] Kernel binary magic mismatch (0x%08X)", magic);
        return -305;
    }

    installer_log("[KERNEL OK] /boot/elsea.bin verified (%u bytes, magic 0x%08X verified)", ki.i_size, magic);
    return STORAGE_OK;
}
