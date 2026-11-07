# Physical Hardware Compatibility Matrix & Readiness Assessment (Sprint 4 Phase 6)

## 1. Objective and Policy
This report documents the hardware subsystem compatibility of ELSEA OS for release validation.
In accordance with engineering guidelines, **QEMU and OVMF virtualization success must not be treated as bare-metal hardware certification**. No claim of modern physical hardware readiness is made without physical validation on real silicon.

## 2. Hardware Subsystem Compatibility Matrix

| Subsystem / Controller | Classification | Description & Current Implementation State | Physical Hardware Readiness Notes |
| :--- | :--- | :--- | :--- |
| **UEFI Firmware** | **Implemented but not tested on hardware** | `BOOTX64.EFI` successfully interacts with standard UEFI 2.x interfaces via OVMF (System Table, Boot Services, Memory Map, GOP). | Physical firmware implementations (InsydeH2O, AMI Aptio, Phoenix) often exhibit quirks with memory descriptor boundaries and GOP mode indices. |
| **GOP Display Output** | **Implemented but not tested on hardware** | Discovers linear framebuffer at 1280x800x32 bpp, passes base address to kernel, maps via VMM64, displays LVGL desktop. | Real discrete/integrated GPUs (Intel UHD, AMD Radeon, NVIDIA) may report different default resolutions or non-linear strides requiring runtime mode setting. |
| **PS/2 Keyboard & Mouse** | **Implemented but not tested on hardware** | Standard i8042 controller on IRQ1 (keyboard) and IRQ12 (mouse) handling scan code translation and 3-byte mouse packets. | Modern laptops and desktop motherboards frequently omit physical PS/2 controllers, relying on USB HID emulation (Legacy USB Support in BIOS/UEFI setup). |
| **ATA / IDE Storage (PIO)**| **Implemented but not tested on hardware** | Primary IDE controller (ports 0x1F0..0x1F7) supporting 28-bit/48-bit LBA sector reading and writing. | Modern PCs and servers have removed legacy PATA/IDE controllers entirely; SATA controllers operate in AHCI mode by default. |
| **MBR Partitioning** | **Implemented and tested** | Standard Master Boot Record partition parser validating 0x83 Linux partitions and LBA sector alignment. | Certified across both 32-bit and 64-bit test suites. |
| **GPT Partitioning** | **Implemented and tested** | GUID Partition Table parser validating EFI System Partition and Linux Filesystem GUIDs. | Certified on UEFI test images (`uefi_disk.img`). |
| **EXT2 Filesystem** | **Implemented and tested** | Native read-write EXT2 driver with 1KB blocks, 32768 inodes, and indirect block allocation. | Validated with host `e2fsck -fn` returning clean exit code 0 across multiple cold boots. |
| **PCI Device Discovery** | **Partially implemented** | 32-bit kernel includes PCI configuration space scanner (`src/pci.c`); 64-bit kernel currently relies on UEFI bootloader device discovery. | Full PCI Express (PCIe) Enhanced Configuration Mechanism (ECAM) via ACPI MCFG table is not yet implemented in 64-bit kernel. |
| **AHCI (SATA)** | **Partially implemented** | 32-bit storage probe detects AHCI ABAR registers (`src/storage/storage_ahci.c`); 64-bit kernel lacks DMA AHCI command submission engine. | Mandatory for modern bare-metal SATA SSDs and HDDs. Scheduled for future hardware enablement sprint. |
| **NVMe (PCIe Storage)** | **Partially implemented** | Basic identification and queue probing in 32-bit test harness; 64-bit NVMe submission/completion queue driver not implemented. | Mandatory for modern NVMe M.2 solid-state drives. Scheduled for future hardware enablement sprint. |
| **USB xHCI Controller** | **Partially implemented** | 32-bit skeleton code exists in `src/xhci.c`; not integrated into 64-bit kernel. | Required for native USB 3.0 controller support on modern motherboards. |
| **USB HID (Keyb/Mouse)** | **Partially implemented** | 32-bit USB HID report parser exists; 64-bit kernel currently relies on PS/2 emulation. | Bare-metal systems without Legacy USB Emulation in UEFI firmware will not receive keyboard/mouse input without native USB HID. |
| **ACPI Power Management**| **Partially implemented** | 32-bit RSDP/MADT parser in `src/acpi.c`; 64-bit kernel receives memory map from UEFI and does not parse DSDT/SSDT tables. | Needed for ACPI shutdown (`sys_reboot` / `sys_poweroff`), multicore AP startup, and battery status. |

---

## 3. Physical Hardware Validation Strategy & Checklist

Prior to any physical bare-metal hardware validation:
1. **Safety Boundary**: Never write directly to physical disk drives containing Windows, macOS, or Linux installations without dedicated offline removable media.
2. **Target Hardware Requirements**:
   - Motherboard with UEFI 2.3.1+ 64-bit firmware.
   - Firmware option "Legacy USB Support" enabled (to ensure USB keyboard/mouse are mapped via i8042 emulation).
   - SATA controller operating in IDE / Compatibility mode, or USB mass storage flash drive mapped as BIOS/UEFI drive.
   - Standard 1080p or 16:10 display supporting 1280x800 GOP resolution.
3. **Formal Readiness Classification**:
   **ELSEA OS Release Candidate is QEMU-CERTIFIED. PHYSICAL HARDWARE VALIDATION PENDING.**

