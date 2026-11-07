#include "rootfs64.h"
#include "arch/x86_64/storage/storage64.h"
#include "arch/x86_64/drivers/serial64.h"

int rootfs64_init_persistent(void) {
    /* Delegate to unified storage manager */
    return storage64_mount_root();
}

bool rootfs64_is_persistent(void) {
    return storage64_is_persistent();
}
