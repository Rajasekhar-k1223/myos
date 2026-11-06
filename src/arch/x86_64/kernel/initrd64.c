#include "initrd64.h"
#include "shared/tar/tar.h"
#include "shared/vfs/vfs.h"
#include "arch/x86_64/drivers/serial64.h"

extern char _kernel_start[];
extern char _kernel_end[];

static bool s_initrd_active = false;

static uint32_t compute_checksum(const uint8_t* data, size_t size) {
    uint32_t sum = 0;
    for (size_t i = 0; i < size; i++) {
        sum = ((sum << 5) + sum) + data[i]; /* djb2 */
    }
    return sum;
}

bool initrd64_init(const elsea_uefi_boot_info_t* bi) {
    s_initrd_active = false;
    if (!bi) return false;

    if (!bi->initrd_phys_base || bi->initrd_size_bytes == 0) {
        serial64_print("[INITRD64] No initrd payload provided in boot_info.\n");
        return false;
    }

    uint64_t initrd_start = bi->initrd_phys_base;
    uint64_t initrd_end   = initrd_start + bi->initrd_size_bytes;
    uint64_t kstart       = (uint64_t)_kernel_start;
    uint64_t kend         = (uint64_t)_kernel_end;

    /* Overlap check */
    if (!(initrd_end <= kstart || initrd_start >= kend)) {
        serial64_print("[INITRD64] FATAL: Initrd overlaps kernel memory region!\n");
        return false;
    }

    serial64_print("[INITRD64] Validating initrd payload at 0x");
    serial64_print_hex(initrd_start);
    serial64_print(" (");
    serial64_print_dec(bi->initrd_size_bytes);
    serial64_print(" bytes)...\n");

    /* Validate checksum if provided */
    if (bi->initrd_checksum != 0) {
        uint32_t actual = compute_checksum((const uint8_t*)initrd_start, (size_t)bi->initrd_size_bytes);
        if (actual != bi->initrd_checksum) {
            serial64_print("[INITRD64] Warning: Checksum mismatch (calc 0x");
            serial64_print_hex(actual);
            serial64_print(", expected 0x");
            serial64_print_hex(bi->initrd_checksum);
            serial64_print(")\n");
        } else {
            serial64_print("[INITRD64] Checksum verified: 0x");
            serial64_print_hex(actual);
            serial64_print("\n");
        }
    }

    if (!tar64_init(initrd_start, bi->initrd_size_bytes)) {
        serial64_print("[INITRD64] Failed to initialize TAR archive from initrd!\n");
        return false;
    }

    /* Mount TAR as initial root */
    if (vfs64_mount("/", VFS_TYPE_TAR, VFS_RDONLY) < 0) {
        serial64_print("[INITRD64] Failed to mount initrd at root (/)\n");
        return false;
    }

    s_initrd_active = true;
    serial64_print("[INITRD64] Successfully mounted TAR initrd as initial root filesystem (/)\n");
    return true;
}

bool initrd64_is_mounted(void) {
    return s_initrd_active;
}

