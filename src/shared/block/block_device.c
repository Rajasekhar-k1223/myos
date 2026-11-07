#include "block_device.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static block_device_t* s_devices[BLOCK_MAX_DEVICES] = {0};
static uint32_t s_device_count = 0;

int block_register_device(block_device_t* dev) {
    if (!dev) return BLOCK_ERR_INVALID;
    if (s_device_count >= BLOCK_MAX_DEVICES) {
        serial64_print("[BLOCK ERR] Maximum device count reached (");
        serial64_print_dec(BLOCK_MAX_DEVICES);
        serial64_print(")\n");
        return BLOCK_ERR_NOSUPPORT;
    }

    /* Enforce Phase 8 Read-Only Policy */
    dev->read_only = true;
    dev->is_online = true;
    if (dev->sector_size == 0) {
        dev->sector_size = BLOCK_SECTOR_SIZE_DEFAULT;
    }
    if (dev->state == BLOCK_STATE_UNKNOWN) {
        dev->state = BLOCK_STATE_READY;
    }

    /* Assign system ID */
    dev->id = s_device_count;
    s_devices[s_device_count++] = dev;

    serial64_print("[BLOCK] Registered device ");
    serial64_print(dev->name);
    serial64_print(": ");
    serial64_print_dec(dev->sector_count);
    serial64_print(" sectors (");
    serial64_print_dec((dev->sector_count * dev->sector_size) / (1024 * 1024));
    serial64_print(" MiB, Read-Only: YES) [Type: ");
    serial64_print(block_device_type_name(dev->type));
    serial64_print(", State: ");
    serial64_print(block_device_state_name(dev->state));
    serial64_print("]\n");

    return BLOCK_OK;
}

int block_unregister_device(block_device_t* dev) {
    if (!dev) return BLOCK_ERR_INVALID;

    for (uint32_t i = 0; i < s_device_count; i++) {
        if (s_devices[i] == dev) {
            dev->state = BLOCK_STATE_REMOVED;
            dev->is_online = false;

            serial64_print("[BLOCK] Unregistered device ");
            serial64_print(dev->name);
            serial64_print(" (marked REMOVED)\n");

            /* Shift remaining entries left */
            for (uint32_t j = i; j < s_device_count - 1; j++) {
                s_devices[j] = s_devices[j + 1];
            }
            s_devices[s_device_count - 1] = NULL;
            s_device_count--;
            return BLOCK_OK;
        }
    }
    return BLOCK_ERR_INVALID;
}

block_device_t* block_get_device(uint32_t index) {
    if (index >= s_device_count) return NULL;
    return s_devices[index];
}

block_device_t* block_find_by_name(const char* name) {
    if (!name) return NULL;
    for (uint32_t i = 0; i < s_device_count; i++) {
        if (s_devices[i] && strcmp(s_devices[i]->name, name) == 0) {
            return s_devices[i];
        }
    }
    return NULL;
}

uint32_t block_get_device_count(void) {
    return s_device_count;
}

int block_device_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf || count == 0) {
        return BLOCK_ERR_INVALID;
    }

    if (dev->state == BLOCK_STATE_REMOVED || dev->state == BLOCK_STATE_FAILED) {
        serial64_print("[BLOCK ERR] Attempted read on unavailable device ");
        serial64_print(dev->name);
        serial64_print("\n");
        return BLOCK_ERR_IO;
    }

    if (!block_device_check_bounds(dev, lba, count)) {
        serial64_print("[BLOCK ERR] Out-of-bounds LBA read rejected on ");
        serial64_print(dev->name);
        serial64_print("\n");
        return BLOCK_ERR_BOUNDS;
    }

    if (!dev->ops || !dev->ops->read) {
        return BLOCK_ERR_NOSUPPORT;
    }

    int rc = dev->ops->read(dev, lba, count, buf);
    if (rc != BLOCK_OK) {
        block_device_report_error(dev, rc);
    }
    return rc;
}

int block_device_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    (void)lba;
    (void)count;
    (void)buf;

    /* SPRINT 5 PHASE 8 MANDATE: WRITE ACCESS STRICTLY BLOCKED */
    if (dev) {
        serial64_print("[BLOCK WARN] Write rejected: device ");
        serial64_print(dev->name);
        serial64_print(" is operating under strict READ-ONLY enforcement.\n");
    }
    return BLOCK_ERR_READONLY;
}

int block_device_set_state(block_device_t* dev, block_device_state_t state) {
    if (!dev) return BLOCK_ERR_INVALID;
    dev->state = state;
    if (state == BLOCK_STATE_FAILED || state == BLOCK_STATE_REMOVED) {
        dev->is_online = false;
    } else {
        dev->is_online = true;
    }
    return BLOCK_OK;
}

block_device_state_t block_device_get_state(const block_device_t* dev) {
    if (!dev) return BLOCK_STATE_UNKNOWN;
    return dev->state;
}

const char* block_device_state_name(block_device_state_t state) {
    switch (state) {
        case BLOCK_STATE_DISCOVERED:   return "DISCOVERED";
        case BLOCK_STATE_INITIALIZING: return "INITIALIZING";
        case BLOCK_STATE_READY:        return "READY";
        case BLOCK_STATE_DEGRADED:     return "DEGRADED";
        case BLOCK_STATE_FAILED:       return "FAILED";
        case BLOCK_STATE_REMOVED:      return "REMOVED";
        default:                       return "UNKNOWN";
    }
}

const char* block_device_type_name(block_dev_type_t type) {
    switch (type) {
        case BLOCK_DEV_ATA:  return "ATA";
        case BLOCK_DEV_AHCI: return "AHCI";
        case BLOCK_DEV_NVME: return "NVME";
        default:             return "UNKNOWN";
    }
}

uint64_t block_device_get_capacity_bytes(const block_device_t* dev) {
    if (!dev) return 0;
    return dev->sector_count * dev->sector_size;
}

uint64_t block_device_get_capacity_sectors(const block_device_t* dev) {
    if (!dev) return 0;
    return dev->sector_count;
}

uint32_t block_device_get_sector_size(const block_device_t* dev) {
    if (!dev) return BLOCK_SECTOR_SIZE_DEFAULT;
    return (dev->sector_size > 0) ? dev->sector_size : BLOCK_SECTOR_SIZE_DEFAULT;
}

void block_device_report_error(block_device_t* dev, int error_code) {
    if (!dev) return;
    dev->error_count++;
    dev->last_error = error_code;

    if (dev->error_count >= 5) {
        dev->state = BLOCK_STATE_FAILED;
        dev->is_online = false;
        serial64_print("[BLOCK ERR] Device ");
        serial64_print(dev->name);
        serial64_print(" transitioned to FAILED after repeated I/O errors.\n");
    } else if (dev->error_count >= 2 && dev->state == BLOCK_STATE_READY) {
        dev->state = BLOCK_STATE_DEGRADED;
        serial64_print("[BLOCK WARN] Device ");
        serial64_print(dev->name);
        serial64_print(" transitioned to DEGRADED.\n");
    }
}

void block_device_clear_errors(block_device_t* dev) {
    if (!dev) return;
    dev->error_count = 0;
    dev->last_error = BLOCK_OK;
    if (dev->state == BLOCK_STATE_DEGRADED) {
        dev->state = BLOCK_STATE_READY;
    }
}
