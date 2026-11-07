#ifndef ELSEA_X86_64_APIC64_H
#define ELSEA_X86_64_APIC64_H

#include <stdint.h>
#include <stdbool.h>

#define IA32_APIC_BASE_MSR          0x1B
#define APIC_BASE_BSP               (1ULL << 8)
#define APIC_BASE_X2APIC_ENABLE     (1ULL << 10)
#define APIC_BASE_GLOBAL_ENABLE     (1ULL << 11)
#define APIC_BASE_ADDR_MASK         0xFFFFFF000ULL

/* Local APIC MMIO Register Offsets (in bytes) */
#define APIC_REG_ID                 0x020
#define APIC_REG_VER                0x030
#define APIC_REG_TPR                0x080
#define APIC_REG_APR                0x090
#define APIC_REG_PPR                0x0A0
#define APIC_REG_EOI                0x0B0
#define APIC_REG_RRD                0x0C0
#define APIC_REG_LDR                0x0D0
#define APIC_REG_DFR                0x0E0
#define APIC_REG_SPURIOUS           0x0F0
#define APIC_REG_ISR0               0x100
#define APIC_REG_TMR0               0x180
#define APIC_REG_IRR0               0x200
#define APIC_REG_ESR                0x280
#define APIC_REG_ICR_LOW            0x300
#define APIC_REG_ICR_HIGH           0x310
#define APIC_REG_LVT_TIMER          0x320
#define APIC_REG_LVT_THERMAL        0x330
#define APIC_REG_LVT_PERF           0x340
#define APIC_REG_LVT_LINT0          0x350
#define APIC_REG_LVT_LINT1          0x360
#define APIC_REG_LVT_ERROR          0x370
#define APIC_REG_TIMER_INITCNT      0x380
#define APIC_REG_TIMER_CURRCNT      0x390
#define APIC_REG_TIMER_DIV          0x3E0

/* Interrupt Vector Allocations */
#define APIC_TIMER_VECTOR           0x40  /* 64 */
#define APIC_ERROR_VECTOR           0xFE  /* 254 */
#define APIC_SPURIOUS_VECTOR        0xFF  /* 255 */

typedef struct {
    bool     supported;
    bool     x2apic_supported;
    bool     enabled;
    bool     is_bsp;
    uint64_t phys_base;
    uint64_t virt_base;
    uint8_t  apic_id;
    uint8_t  version;
    uint8_t  max_lvt;
    uint32_t spurious_count;
    uint32_t error_count;
} apic64_status_t;

#define APIC_MAX_CORES              64

typedef struct {
    uint8_t  apic_id;
    uint8_t  acpi_uid;
    bool     enabled;
    bool     is_bsp;
} smp_core_info_t;

typedef struct {
    uint32_t        total_cores;
    uint32_t        enabled_cores;
    uint8_t         bsp_apic_id;
    smp_core_info_t cores[APIC_MAX_CORES];
} smp_topology_t;

int  apic64_init(void);
bool apic64_is_active(void);
void apic64_eoi(void);
uint8_t apic64_get_id(void);
uint32_t apic64_read(uint32_t reg);
void apic64_write(uint32_t reg, uint32_t val);
const apic64_status_t* apic64_get_status(void);
void apic64_handle_spurious(void);
void apic64_handle_error(void);
void apic64_test(void);

void smp64_init_topology(void);
const smp_topology_t* smp64_get_topology(void);
void apic64_print_diagnostics(void);

#endif /* ELSEA_X86_64_APIC64_H */
