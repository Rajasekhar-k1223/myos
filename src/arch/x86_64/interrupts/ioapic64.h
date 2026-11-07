#ifndef ELSEA_X86_64_IOAPIC64_H
#define ELSEA_X86_64_IOAPIC64_H

#include <stdint.h>
#include <stdbool.h>
#include "../drivers/acpi64.h"

#define IOAPIC_REG_ID               0x00
#define IOAPIC_REG_VER              0x01
#define IOAPIC_REG_ARB              0x02
#define IOAPIC_REG_REDTBL_BASE      0x10

#define IOAPIC_REDTBL_MASK          (1U << 16)
#define IOAPIC_REDTBL_TRIGGER_LEVEL (1U << 15)
#define IOAPIC_REDTBL_REMOTE_IRR    (1U << 14)
#define IOAPIC_REDTBL_POLARITY_LOW  (1U << 13)
#define IOAPIC_REDTBL_DELIV_STATUS  (1U << 12)
#define IOAPIC_REDTBL_DEST_LOGICAL  (1U << 11)

#define IOAPIC_DELIV_FIXED          0x000
#define IOAPIC_DELIV_LOWEST_PRIO    0x100
#define IOAPIC_DELIV_SMI            0x200
#define IOAPIC_DELIV_NMI            0x400
#define IOAPIC_DELIV_INIT           0x500
#define IOAPIC_DELIV_ExtINT         0x700

typedef struct {
    uint8_t  id;
    uint64_t phys_base;
    uint64_t virt_base;
    uint32_t gsi_base;
    uint8_t  version;
    uint8_t  max_redirections; /* Count is max_redirections + 1 */
} ioapic_device_t;

typedef struct {
    bool            initialized;
    uint32_t        ioapic_count;
    ioapic_device_t devices[ACPI_MAX_IOAPICS];
    uint32_t        iso_count;
} ioapic64_inventory_t;

int  ioapic64_init(void);
bool ioapic64_is_active(void);
const ioapic64_inventory_t* ioapic64_get_inventory(void);

uint32_t ioapic64_read(uint8_t ioapic_idx, uint8_t reg);
void     ioapic64_write(uint8_t ioapic_idx, uint8_t reg, uint32_t val);

int  ioapic64_route_gsi(uint32_t gsi, uint8_t vector, uint8_t dest_apic_id, bool level_triggered, bool active_low, bool masked);
int  ioapic64_route_isa_irq(uint8_t isa_irq, uint8_t vector, uint8_t dest_apic_id, bool masked);
int  ioapic64_set_mask(uint32_t gsi, bool masked);
bool ioapic64_map_isa_irq(uint8_t isa_irq, uint32_t* out_gsi, bool* out_level, bool* out_low);

void ioapic64_test(void);

#endif /* ELSEA_X86_64_IOAPIC64_H */

