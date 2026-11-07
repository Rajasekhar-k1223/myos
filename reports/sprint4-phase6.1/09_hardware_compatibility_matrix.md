# Physical Hardware Compatibility Matrix (Sprint 4 Phase 6.1)

## 1. Classification Definitions
- **QEMU Verified**: Fully implemented and validated across automated virtualization test suites.
- **Physical Hardware Verified**: Validated on real bare-metal silicon during prior certified hardware phases.
- **Implemented but Untested**: Code is complete and conforms to specification, but has not yet executed on bare-metal silicon.
- **Partially Implemented**: Skeleton or partial feature support exists; requires driver completion before bare-metal deployment.
- **Not Implemented**: Feature not implemented in this release candidate.

## 2. Comprehensive Subsystem Matrix

| Component / Subsystem | Implementation Classification | Virtualization State | Physical Hardware Readiness State |
| :--- | :--- | :--- | :--- |
| **UEFI 2.x Firmware** | **Implemented but Untested** | Fully verified via OVMF x86-64 | Conforms to UEFI 2.3+ ABI; requires bare-metal validation |
| **GOP Linear Framebuffer** | **Implemented but Untested** | 1280x800x32 bpp verified | Display resolution depends on motherboard/GPU default mode |
| **CPU Long Mode (x86-64)** | **QEMU Verified** | 64-bit Long Mode, GDT64, TSS64 | Supported on all modern Intel Core / AMD Ryzen processors |
| **Physical Memory (PMM64)**| **QEMU Verified** | Maps 512 MB to 2 GB frames | Reads EFI memory map; handles conventional and reclaimable RAM |
| **SATA / IDE Storage** | **Implemented but Untested** | ATA PIO Mode ports 0x1F0..0x1F7| PATA/IDE mode requires IDE emulation in firmware setup |
| **SATA AHCI Controller** | **Partially Implemented** | Probed in 32-bit storage suite | 64-bit DMA AHCI driver not implemented |
| **NVMe PCIe Storage** | **Partially Implemented** | Probed in 32-bit storage suite | 64-bit NVMe queue driver not implemented |
| **USB xHCI Controller** | **Partially Implemented** | Capability parse in 32-bit | Native 64-bit xHCI driver not implemented |
| **USB Keyboard & Mouse** | **Partially Implemented** | Relies on i8042 PS/2 emulation | Requires "Legacy USB Support" enabled in firmware |
| **PS/2 i8042 Devices** | **Physical Hardware Verified** | Verified on QEMU and Bare-Metal | Validated in Sprint 3 Phase 3 bare-metal audit |
| **ACPI Subsystem** | **Partially Implemented** | RSDP/MADT parse in 32-bit | 64-bit kernel receives memory map via UEFI boot info |
| **Display Mode Setting** | **Implemented but Untested** | Fixed at 1280x800x32 bpp | Dynamic runtime mode switching without reboot not supported |

---

## 3. Physical Hardware Readiness Summary
ELSEA OS 2.0.0-rc1 is ready for preliminary bare-metal UEFI boot testing using removable USB media on x86-64 machines configured with:
1. UEFI boot enabled, Secure Boot disabled.
2. Legacy USB Support enabled (for keyboard/mouse).
3. Primary SATA controller in IDE/Compatibility mode, or running directly from USB flash storage.

