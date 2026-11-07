# ELSEA OS – Sprint 5 Phase 3: SMP Topology & Core Inventory
**Report ID**: `07_smp_topology_and_core_inventory.md`  
**Date**: November 7, 2026  
**Subsystem**: Multi-Core Topology / ACPI MADT / Local APIC ID Discovery  
**Status**: COMPLETED & VERIFIED

---

## 1. Objective & Scope Boundaries

While full Symmetric Multiprocessing (SMP) core initialization (SIPI sequence, per-core stacks, per-core PML4 page tables) belongs to a dedicated future milestone, modern hardware readiness requires that the kernel:
1. Accurately discover the processor topology and all logical/physical cores from ACPI.
2. Read and record each processor's hardware Local APIC ID.
3. Identify the Bootstrap Processor (BSP) versus Application Processors (APs).
4. Maintain single-BSP execution invariance in Phase 3 without inadvertently waking uninitialized APs.

---

## 2. ACPI MADT Parsing & Core Enumeration

The ACPI MADT (Multiple APIC Description Table) declares processor Local APIC structures (Entry Type 0):
```c
typedef struct {
    uint8_t  acpi_processor_uid;
    uint8_t  apic_id;
    uint32_t flags;            /* Bit 0 = Enabled */
} acpi_madt_lapic_t;
```

In `smp64_init_topology()`:
1. The kernel queries `apic64_get_id()`, which reads bits 24–31 of `APIC_REG_ID` (`0x20`), identifying the BSP's physical APIC ID (`0`).
2. Iterates over all parsed MADT Local APIC entries:
   - Records `apic_id`, `acpi_processor_uid`, and `flags`.
   - Compares each core's `apic_id` to the BSP ID to flag `is_bsp`.
   - Counts `total_cores` and `enabled_cores`.

---

## 3. Discovered Multi-Core Topology

In our validated 4-core test environment:

```
ELSEA OS SMP Core Topology
==========================
Total Discovered Cores: 4
Total Enabled Cores:    4
Bootstrap Core (BSP):   APIC ID 0

+--------+---------+--------------------+---------+---------+
| Index  | APIC ID | ACPI Processor UID | Role    | State   |
+--------+---------+--------------------+---------+---------+
| Core 0 |    0    |         0          | BSP     | Online  |
| Core 1 |    1    |         1          | AP      | Standby |
| Core 2 |    2    |         2          | AP      | Standby |
| Core 3 |    3    |         3          | AP      | Standby |
+--------+---------+--------------------+---------+---------+
```

---

## 4. Single-BSP Execution Guarantee

In compliance with Phase 3 scope boundaries:
1. No Startup IPIs (SIPI, `ICR_LOW` delivery mode `0x600`) are transmitted across the APIC bus.
2. All interrupt routing in the IOAPIC redirection table is explicitly targeted to the BSP (`dest_apic_id = 0`).
3. Application Processors remain in firmware-controlled halt or wait-for-SIPI state.
4. All kernel tasks, scheduler ticks, syscalls, and userspace processes execute strictly on Core 0.

---

## 5. Verification Results

In automated tests:
- `[PASS] SMP-01`: 4 cores successfully discovered from MADT with APIC IDs 0, 1, 2, 3; BSP confirmed as APIC ID 0; zero unauthorized AP boot attempts observed.

---
*End of Report 07.*

