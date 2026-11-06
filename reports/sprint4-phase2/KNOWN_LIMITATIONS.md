# ELSEA OS – Sprint 4 Phase 2 Known Limitations & Scope Boundaries
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Engineering Audit & Milestone Roadmap**
**Status: Certified / Implementation Complete**

---

## 1. Scope Boundaries Preserved

In strict accordance with the Sprint 4 Phase 2 objective, implementation was focused exclusively on establishing the **native 64-bit CPU, memory, interrupt, console, and handoff foundation**.

To safeguard release stability and avoid architectural regressions, high-level subsystems were intentionally omitted from Phase 2. This report documents the exact boundary lines and future scheduling.

---

## 2. Implementation Status Classification

| Subsystem / Capability | Architectural Layer | Sprint 4 Phase 2 Status | Scheduled Milestone |
|---|---|---|---|
| **UEFI Bootloader (`BOOTX64.EFI`)** | UEFI Firmware | **IMPLEMENTED & CERTIFIED** | Phase 1 & 2 Complete |
| **Boot ABI v2 (`boot_info.h`)** | Shared / Firmware | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **64-Bit Entry (`entry.S`)** | Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **64-Bit GDT & TSS (IST1)** | Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **64-Bit IDT & Exception Handling** | Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **CPUID & FPU/SSE Extensions** | Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **Physical Memory Manager (PMM64)**| Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **4-Level Paging System (VMM64)** | Native x86-64 Core | **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **GOP Framebuffer Console** | Native x86-64 Drivers| **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **COM1 Serial Telemetry Driver** | Native x86-64 Drivers| **IMPLEMENTED & CERTIFIED** | Phase 2 Complete |
| **32-Bit BIOS Persistent Root** | 32-Bit Legacy Build | **CERTIFIED ZERO REGRESSION**| Retained / Continuous |
| **AHCI SATA Driver (64-Bit)** | Native x86-64 Drivers| Deferred | **Sprint 4 Phase 3** |
| **NVMe Storage Driver (64-Bit)** | Native x86-64 Drivers| Deferred | **Sprint 4 Phase 3** |
| **VFS & EXT2 Migration (64-Bit)** | Portable Core | Deferred | **Sprint 4 Phase 3** |
| **ELF64 Userspace Process Loader**| Userspace Subsystem | Deferred | **Sprint 4 Phase 4** |
| **AMD64 SYSCALL/SYSRET Interface** | Kernel Core ABI | Deferred | **Sprint 4 Phase 4** |
| **LVGL v8 Desktop Compositor (64b)**| Userspace GUI | Deferred | **Sprint 4 Phase 4** |
| **Hybrid Hybrid Installation Media**| Distribution / Media| Deferred | **Sprint 4 Phase 5** |

---

## 3. Known Limitations & Technical Details

1. **64-Bit Paging Identity Mapping Extent:**
   - *Limitation:* The initial PML4 hierarchy maps the first 4 GiB of physical memory using 2 MiB huge pages. On systems with physical RAM exceeding 4 GiB, pages above 4 GiB are tracked by PMM64 in its bitmap but cannot be dereferenced by virtual addresses until dynamically mapped by `vmm64_map_page()`.
   - *Mitigation:* This matches the design of FreeBSD and Linux early boot architectures. Dynamic mapping is functional and verified by Test G.

2. **Legacy PIC vs Local APIC:**
   - *Limitation:* The 64-bit kernel currently handles CPU exceptions (vectors 0..31) and software vectors. Hardware IRQ routing via the Local APIC and I/O APIC is deferred.
   - *Mitigation:* In UEFI systems, the legacy 8259 PIC is masked by firmware prior to handoff. Local APIC initialization will be added alongside the timer driver in Phase 4.

3. **Storage Access in 64-Bit Mode:**
   - *Limitation:* `kernel64.bin` relies on `BOOTX64.EFI` to load binaries into physical memory during boot services. Once `ExitBootServices` returns, the 64-bit kernel cannot read additional disk sectors until native AHCI/NVMe drivers are initialized.
   - *Mitigation:* This is the standard UEFI bootstrap workflow and is scheduled for implementation in Phase 3.

---

## 4. Next Phase Objectives (Sprint 4 Phase 3)

1. Implement native 64-bit PCI bus enumeration.
2. Port AHCI SATA and NVMe storage drivers to 64-bit mode using `src/shared/types64.h`.
3. Mount the persistent EXT2 partition under 64-bit VMM64.
4. Verify root filesystem persistence in UEFI mode.

