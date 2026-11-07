#include "recovery64.h"
#include "shared/block/block_device.h"
#include "partition_manager64.h"
#include "fs_probe64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"
#include "arch/x86_64/drivers/fbconsole64.h"

static recovery_status_t s_recovery_status = {
    .is_active = false,
    .initrd_available = true,
    .trigger_reason = "None",
    .recovery_boot_count = 0
};

int recovery64_init(bool auto_triggered, const char* reason) {
    s_recovery_status.is_active = auto_triggered;
    s_recovery_status.initrd_available = true;
    if (reason) {
        strncpy(s_recovery_status.trigger_reason, reason, sizeof(s_recovery_status.trigger_reason) - 1);
    } else {
        strncpy(s_recovery_status.trigger_reason, "Persistent root fallback", sizeof(s_recovery_status.trigger_reason) - 1);
    }

    if (auto_triggered) {
        s_recovery_status.recovery_boot_count++;
        serial64_print("\n=======================================================\n");
        serial64_print("  ELSEA OS — NATIVE RECOVERY & DIAGNOSTIC ENVIRONMENT  \n");
        serial64_print("=======================================================\n");
        serial64_print("[RECOVERY] Trigger reason: ");
        serial64_print(s_recovery_status.trigger_reason);
        serial64_print("\n");
        serial64_print("[RECOVERY] Active Root: TAR Initrd (Preserved at /)\n");
        serial64_print("[RECOVERY] Persistent Storage: READ-ONLY / Non-destructive mode\n");
        serial64_print("[RECOVERY] System shell and recovery tools available.\n\n");

        fbconsole64_printf("[RECOVERY] Active: %s (Initrd Root)\n", s_recovery_status.trigger_reason);
    }
    return 0;
}

bool recovery64_is_active(void) {
    return s_recovery_status.is_active;
}

const recovery_status_t* recovery64_get_status(void) {
    return &s_recovery_status;
}

void recovery64_print_diagnostic_banner(void) {
    serial64_print("\n--- ELSEA OS Recovery Diagnostics ---\n");
    serial64_print("  State:           ");
    serial64_print(s_recovery_status.is_active ? "ACTIVE (RECOVERY SHELL)" : "STANDBY");
    serial64_print("\n  Trigger Reason:  ");
    serial64_print(s_recovery_status.trigger_reason);
    serial64_print("\n  Initrd Root:     ");
    serial64_print(s_recovery_status.initrd_available ? "AVAILABLE" : "UNAVAILABLE");
    serial64_print("\n  Physical Writes: BLOCKED (Read-Only Safety)\n");
}

void recovery64_list_storage(void) {
    serial64_print("[RECOVERY] Discovered Block Devices:\n");
    uint32_t cnt = block_get_device_count();
    if (cnt == 0) {
        serial64_print("  No storage devices registered.\n");
        return;
    }
    for (uint32_t i = 0; i < cnt; i++) {
        block_device_t* dev = block_get_device(i);
        if (!dev) continue;
        serial64_print("  - ");
        serial64_print(dev->name);
        serial64_print(": ");
        serial64_print(block_device_type_name(dev->type));
        serial64_print(" [");
        serial64_print(block_device_state_name(dev->state));
        serial64_print("], ");
        serial64_print_dec(dev->sector_count);
        serial64_print(" sectors, errors: ");
        serial64_print_dec(dev->error_count);
        serial64_print("\n");
    }
}

