#ifndef ELSEA_ARCH_X86_64_POWER64_H
#define ELSEA_ARCH_X86_64_POWER64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Power Management Reset Methods */
#define POWER_RESET_METHOD_NONE         0
#define POWER_RESET_METHOD_ACPI_IO      1
#define POWER_RESET_METHOD_ACPI_MMIO    2
#define POWER_RESET_METHOD_PCI_CF9      3
#define POWER_RESET_METHOD_PS2_KBD      4
#define POWER_RESET_METHOD_TRIPLE_FAULT 5

/* Power Management States */
#define POWER_STATE_IDLE                0
#define POWER_STATE_SHUTTING_DOWN       1
#define POWER_STATE_REBOOTING           2
#define POWER_STATE_FAILED              3

/* Power Management Actions */
#define POWER_ACTION_NONE               0
#define POWER_ACTION_SHUTDOWN           1
#define POWER_ACTION_REBOOT             2

/* Power Capabilities Structure (Shared ABI with Ring 3) */
typedef struct {
    uint32_t s5_supported;
    uint32_t reset_supported;
    uint32_t reset_method;
    uint16_t pm1a_port;
    uint16_t pm1b_port;
    uint8_t  slp_typ_a;
    uint8_t  slp_typ_b;
    uint32_t aml_s5_verified;
    uint32_t fadt_valid;
    uint32_t dsdt_valid;
} power_caps_t;

/* Power Status Structure (Shared ABI with Ring 3) */
typedef struct {
    uint32_t current_state;
    uint32_t last_action;
    int32_t  last_error;
    uint64_t uptime_seconds;
} power_status_t;

/* Subsystem Core APIs */
int  power64_init(void);
int  power64_shutdown(void);
int  power64_reboot(void);
int  power64_get_capabilities(power_caps_t* caps);
int  power64_get_status(power_status_t* status);
void power64_test(void);

#endif /* ELSEA_ARCH_X86_64_POWER64_H */
