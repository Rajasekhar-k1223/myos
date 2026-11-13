#ifndef ELSEA_X86_64_ACPI64_H
#define ELSEA_X86_64_ACPI64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ACPI_MAX_CORES     64
#define ACPI_MAX_IOAPICS   8
#define ACPI_MAX_OVERRIDES 16
#define ACPI_MAX_MCFG_SEGS 8

/* Standard ACPI Generic Address Structure (GAS) Address Space IDs */
#define ACPI_GAS_SPACE_SYSTEM_MEMORY 0
#define ACPI_GAS_SPACE_SYSTEM_IO     1
#define ACPI_GAS_SPACE_PCI_CONFIG    2
#define ACPI_GAS_SPACE_EMBEDDED_CTL  3
#define ACPI_GAS_SPACE_SMBUS         4
#define ACPI_GAS_SPACE_FFH           0x7F

/* Standard ACPI Generic Address Structure (GAS) */
typedef struct {
    uint8_t  address_space_id; /* 0=System Memory, 1=System I/O, 2=PCI Config, 3=EC, 4=SMBus, 0x7F=FFH */
    uint8_t  register_bit_width;
    uint8_t  register_bit_offset;
    uint8_t  access_size;
    uint64_t address;
} __attribute__((packed)) acpi_gas_t;

/* ACPI SDT Standard Header */
typedef struct {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed)) acpi_sdt_header_t;

/* RSDP Descriptor v1 & v2 */
typedef struct {
    char     signature[8];     /* "RSD PTR " */
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;         /* 0 for ACPI 1.0, 2 for ACPI 2.0+ */
    uint32_t rsdt_address;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t  extended_checksum;
    uint8_t  reserved[3];
} __attribute__((packed)) acpi_rsdp_t;

/* MADT Record Types */
typedef struct {
    uint8_t  acpi_processor_uid;
    uint8_t  apic_id;
    uint32_t flags;            /* Bit 0 = Enabled */
} acpi_madt_lapic_t;

typedef struct {
    uint8_t  ioapic_id;
    uint8_t  reserved;
    uint32_t ioapic_address;
    uint32_t global_system_interrupt_base;
} acpi_madt_ioapic_t;

typedef struct {
    uint8_t  bus;              /* 0 = ISA */
    uint8_t  source_irq;       /* ISA IRQ */
    uint32_t gsi;              /* Global System Interrupt */
    uint16_t flags;            /* Polarity & Trigger mode */
} acpi_madt_iso_t;

typedef struct {
    uint32_t x2apic_id;
    uint32_t flags;
    uint32_t acpi_processor_uid;
} acpi_madt_x2apic_t;

/* Parsed MADT Summary */
typedef struct {
    bool     present;
    uint64_t local_apic_address;
    uint32_t flags;
    uint32_t lapic_count;
    acpi_madt_lapic_t lapics[ACPI_MAX_CORES];
    uint32_t ioapic_count;
    acpi_madt_ioapic_t ioapics[ACPI_MAX_IOAPICS];
    uint32_t iso_count;
    acpi_madt_iso_t isos[ACPI_MAX_OVERRIDES];
    uint32_t x2apic_count;
    acpi_madt_x2apic_t x2apics[ACPI_MAX_CORES];
} acpi64_madt_info_t;

/* Parsed FADT Summary */
typedef struct {
    bool       present;
    uint32_t   smi_cmd;
    uint8_t    acpi_enable;
    uint8_t    acpi_disable;
    uint32_t   pm1a_cnt_blk;
    uint32_t   pm1b_cnt_blk;
    uint32_t   flags;
    uint8_t    pm1_cnt_len;
    acpi_gas_t reset_reg;
    uint8_t    reset_value;
    bool       reset_supported;
    uint64_t   dsdt_phys;
    acpi_gas_t x_pm1a_cnt_blk;
    acpi_gas_t x_pm1b_cnt_blk;
    bool       pm1a_gas_valid;
    bool       pm1b_present;
    bool       pm1b_gas_valid;
    uint8_t    s5_slp_typ_a;
    uint8_t    s5_slp_typ_b;
    bool       s5_supported;
    bool       dsdt_valid;
    uint32_t   fadt_validation_flags;
} acpi64_fadt_info_t;

/* Validation and Portability Prototypes */
int  acpi64_validate_fadt_structure(const acpi_sdt_header_t* hdr, acpi64_fadt_info_t* out_info);
int  acpi64_extract_s5_from_aml(const uint8_t* aml_bytes, uint32_t aml_len, uint8_t* out_typ_a, uint8_t* out_typ_b);

/* Parsed HPET Summary */
typedef struct {
    bool       present;
    uint32_t   event_timer_block_id;
    acpi_gas_t address;
    uint8_t    hpet_number;
    uint16_t   main_counter_minimum_clock_tick;
} acpi64_hpet_info_t;

/* Parsed MCFG Segment Allocation */
typedef struct {
    uint64_t base_address;
    uint16_t pci_segment;
    uint8_t  start_bus;
    uint8_t  end_bus;
    uint32_t reserved;
} __attribute__((packed)) acpi_mcfg_allocation_t;

/* Parsed MCFG Summary */
typedef struct {
    bool     present;
    uint32_t allocation_count;
    acpi_mcfg_allocation_t allocations[ACPI_MAX_MCFG_SEGS];
} acpi64_mcfg_info_t;

/* Unified ACPI Status */
typedef struct {
    bool rsdp_valid;
    bool xsdt_valid;
    bool rsdt_valid;
    bool madt_valid;
    bool fadt_valid;
    bool dsdt_valid;
    bool hpet_valid;
    bool mcfg_valid;
    uint8_t acpi_revision;
    uint64_t rsdp_phys;
    uint64_t xsdt_phys;
    uint64_t dsdt_phys;
} acpi64_status_t;

int  acpi64_init(uint64_t rsdp_phys);
int  acpi64_parse_tables(void);
bool acpi64_is_available(void);

const acpi64_status_t*    acpi64_get_status(void);
const acpi64_madt_info_t* acpi64_get_madt_info(void);
const acpi64_fadt_info_t* acpi64_get_fadt_info(void);
const acpi64_hpet_info_t* acpi64_get_hpet_info(void);
const acpi64_mcfg_info_t* acpi64_get_mcfg_info(void);

bool acpi64_get_pcie_ecam(uint16_t segment, uint8_t bus, uint64_t *out_base_address, uint8_t *out_start_bus, uint8_t *out_end_bus);
void acpi64_test(void);

#endif /* ELSEA_X86_64_ACPI64_H */
