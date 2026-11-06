#include "block_device.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static block_device_t* s_devices[BLOCK_MAX_DEVICES] = {0};
static uint32_t s_device_count = 0;

int block_register_device(block_device_t* dev) {
    if (!dev) return BLOCK_ERR_INVALID;
    if (s_device_count >= BLOCK_MAX_DEVICES) return BLOCK_ERR_NOSUPPORT;

    dev->id = s_device_count;
    s_devices[s_device_count++] = dev;

    serial64_print("[BLOCK] Registered device ");
    serial64_print(dev->name);
    serial64_print(": ");
    serial64_print_dec(dev->sector_count);
    serial64_print(" sectors (");
    serial64_print_dec((dev->sector_count * dev->sector_size) / (1024 * 1024));
    serial64_print(" MiB)\n");

    return BLOCK_OK;
}

block_device_t* block_get_device(uint32_t index) {
    if (index >= s_device_count) return NULL;
    return s_devices[index];
}

uint32_t block_get_device_count(void) {
    return s_device_count;
}

