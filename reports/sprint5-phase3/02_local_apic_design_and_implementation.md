# ELSEA OS – Sprint 5 Phase 3: Local APIC Design and Implementation
**Report ID**: `02_local_apic_design_and_implementation.md`  
**Date**: November 7, 2026  
**Subsystem**: Interrupt Management / Local APIC (xAPIC MMIO)  
**Status**: COMPLETED & VERIFIED

---

## 1. Architectural Overview

The Local APIC (Advanced Programmable Interrupt Controller) is the per-core interrupt controller defined by the Intel 64 and IA-32 Architectures Software Developer's Manual (SDM Vol 3A, Chapter 10). In ELSEA OS 2.0.0-rc1, the native x86-64 long-mode kernel now implements a complete, standards-compliant Local APIC driver (`apic64.c`, `apic64.h`).

The subsystem operates in **xAPIC MMIO mode**, which provides deterministic, direct memory-mapped access to the APIC register space at physical address `0xFEE00000` mapped into kernel space through the dynamic Uncacheable (UC) MMIO window.

```mermaid
flowchart TD
    CPUID[CPUID Feature Detection] --> MSR[Read IA32_APIC_BASE_MSR 0x1B]
    MSR --> EnableMSR{Bit 11 Global Enable Set?}
    EnableMSR -- No --> SetMSR[wrmsr 0x1B | 0x800]
    EnableMSR -- Yes --> MMIO[vmm64_map_mmio 0xFEE00000]
    SetMSR --> MMIO
    MMIO --> Regs[Read ID, Version, Max LVT]
    Regs --> SetupTPR[Set TPR = 0x00]
    SetupTPR --> SetupSpur[Set Spurious Reg = 0x1FF]
    SetupSpur --> SetupError[Set LVT Error = 0xFE]
    SetupError --> MaskLVT[Mask Timer, LINT0, LINT1, Perf, Thermal]
    MaskLVT --> InitialEOI[Issue Initial EOI]
    InitialEOI --> Active[Local APIC Active State]
```

---

## 2. Hardware Detection and MSR Configuration

1. **CPUID Feature Bit Detection**:
   The kernel queries CPUID leaf `0x00000001`:
   - `EDX[bit 9]` confirms APIC on-chip hardware support.
   - `ECX[bit 21]` detects x2APIC architectural capability.
2. **`IA32_APIC_BASE_MSR` (0x1B)**:
   - Evaluated via `rdmsr(0x1B)`.
   - Bit 8 (`APIC_BASE_BSP`): Confirmed BSP execution status (`is_bsp = true`).
   - Bit 11 (`APIC_BASE_GLOBAL_ENABLE`): Checked and asserted to ensure the Local APIC is globally active.
   - Bits 12–35: Physical base address validated against ACPI MADT (`0xFEE00000`).

---

## 3. Dynamic MMIO Window Mapping

The 4 KiB APIC register page is dynamically mapped via `vmm64_map_mmio()`:
- **Physical Address**: `0x00000000FEE00000`
- **Virtual Address**: `0xFFFFFF8000000000`
- **Caching Attributes**: Uncacheable (UC) device memory flags (`PWT=1`, `PCD=1`).
- **Register Access Granularity**: Strictly aligned 32-bit volatile memory accesses to prevent partial-bus transaction errors on physical interconnects.

---

## 4. Register Configuration & Vector Allocation

| Offset | Register Name | Programmed Value | Purpose & Architectural Justification |
|--------|---------------|------------------|----------------------------------------|
| `0x020` | `APIC_REG_ID` | `Read-Only` | Read APIC ID (bits 24–31) -> `0` (BSP). |
| `0x030` | `APIC_REG_VER` | `Read-Only` | Discovered Version `0x14`, Max LVT entries: `5`. |
| `0x080` | `APIC_REG_TPR` | `0x00` | Task Priority Register cleared to 0; accepts all interrupt classes. |
| `0x0B0` | `APIC_REG_EOI` | `0x00` | Written on interrupt completion to clear ISR bit. |
| `0x0F0` | `APIC_REG_SPURIOUS` | `0x1FF` | Bit 8 = 1 (APIC Software Enable), Bits 0–7 = `0xFF` (Spurious vector 255). |
| `0x280` | `APIC_REG_ESR` | `0x00` | Error Status Register cleared and monitored. |
| `0x320` | `APIC_REG_LVT_TIMER` | `0x00020040` | Periodic Mode (bit 17 = 1), Unmasked (bit 16 = 0), Vector `0x40` (64). |
| `0x350` | `APIC_REG_LVT_LINT0` | `0x00010000` | Masked to prevent legacy PIC passthrough line interference. |
| `0x360` | `APIC_REG_LVT_LINT1` | `0x00010000` | Masked (NMI delivery managed separately). |
| `0x370` | `APIC_REG_LVT_ERROR` | `0x000000FE` | Unmasked on vector `0xFE` (254). Logs internal APIC bus errors. |

---

## 5. End of Interrupt (EOI) & Spurious Handling Compliance

According to Intel SDM Vol 3A, Section 10.9:
- **Standard Interrupts**: Any hardware interrupt dispatched via Local APIC requires writing `0` to `APIC_REG_EOI` (`0xB0`) to signal completion and allow lower-priority interrupts to proceed.
- **Spurious Interrupts (Vector 0xFF)**: When an interrupt is dropped or cancelled before being serviced, the Local APIC delivers vector `0xFF`. **The processor does NOT set the corresponding bit in the In-Service Register (ISR)**. Therefore, `apic64_handle_spurious()` **strictly refrains from issuing an EOI**, preventing corrupted EOI state.
- **Exceptions (Vectors 0–31) & Syscalls (Vector 128)**: Dispatched directly via IDT gates; never issue an APIC EOI.

---

## 6. Verification Results

In automated validation on the native UEFI kernel (`test_sprint5_phase3_apic.py`):
- `[PASS] APIC-01`: Local APIC initialized, mapped at `0xFFFFFF8000000000`, BSP identified.
- `[PASS] APIC-02`: Local APIC verification suite 4/4 passed.
- `[PASS] APIC-03`: Spurious register configured with `0x1FF` (Vector `0xFF`, Software Enable = 1).
- `[PASS] APIC-04`: Task Priority Register verified at `0x00`.

---
*End of Report 02.*

