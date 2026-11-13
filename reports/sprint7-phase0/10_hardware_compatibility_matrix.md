# ELSEA OS – Sprint 7 Phase 0: Hardware Compatibility Matrix

## 1. Platform & Device Capability Matrix

This matrix documents the exact operational status of platform components across target platforms, virtual hypervisors, and physical hardware architectures.

| Subsystem / Capability | QEMU Virtual Machine | UEFI x86-64 Systems | Legacy BIOS i386 Systems | Intel Platforms | AMD Platforms | Operational Status Label | Notes & Verification Scope |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **UEFI Boot & GOP Framebuffer** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **IMPLEMENTED** | Bootloader handoff, GOP linear framebuffer, 32-bpp software blit verified. |
| **BIOS Boot & Ext2 Root** | `PASS_QEMU` | `NOT_APPLICABLE` | `PASS_QEMU` | Supported | Supported | **IMPLEMENTED** | Sprint 3 frozen baseline (`1c8ab53`), MBR partitioning, 18/18 cold reboots passed. |
| **ACPI Root Table Parser** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **IMPLEMENTED** | RSDP, XSDT, RSDT, MADT, FADT, HPET, MCFG parsed cleanly. |
| **ACPI S5 Soft Shutdown** | Simulated | Missing AML | Simulated Port | Missing AML | Missing AML | **PARTIAL** | Port 0x604 works on QEMU; physical shutdown blocked pending AML `\_S5` evaluation. |
| **ACPI S3 Suspend to RAM** | Untested | Missing | `NOT_APPLICABLE` | Missing | Missing | **MISSING** | No real-mode FACS waking vector, no CPU register save/restore, no driver D3 states. |
| **Local APIC / IOAPIC Routing**| `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **IMPLEMENTED** | xAPIC MMIO, IOAPIC redirection tables, ISA IRQ 1 & 12 routing, periodic timer. |
| **SMP Multi-Core Startup** | Detected | Detected | `NOT_APPLICABLE` | Detected | Detected | **PARTIAL** | MADT detects cores; INIT-SIPI-SIPI and per-CPU TSS/stacks missing. APs offline. |
| **PCI / PCIe ECAM Enumeration**| `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **IMPLEMENTED** | MCFG ECAM + Port I/O fallback, 256 buses, BAR sizing, dynamic MMIO mapping. |
| **DMA Allocator (< 4 GiB)** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **IMPLEMENTED** | Physically contiguous pages, alignment up to 64 KiB, `DMA_MAX_32BIT_ADDR` enforced. |
| **IOMMU (Intel VT-d / AMD-Vi)** | Untested | Missing | `NOT_APPLICABLE` | Missing | Missing | **MISSING** | No ACPI DMAR or IVRS parsing; bus master devices perform direct physical DMA. |
| **NVMe PCIe Storage Driver** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **PHYSICAL_TEST_PENDING** | NVMe 1.4 Admin/IO queues, PRP lists, namespace 1 read/write verified in QEMU. |
| **AHCI SATA Storage Driver** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **PHYSICAL_TEST_PENDING** | AHCI 1.3 HBA MMIO, command list, FIS, PRDT scatter-gather verified in QEMU. |
| **USB xHCI Controller Driver**| `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **PHYSICAL_TEST_PENDING** | xHCI 1.1 operational registers, command/event/transfer rings, slots verified. |
| **USB HID Keyboard & Mouse** | `PASS_QEMU` | Supported | `NOT_APPLICABLE` | Supported | Supported | **PHYSICAL_TEST_PENDING** | HID report descriptor parser, boot protocol, unified input queue active. |
| **Internal Laptop I²C Touchpad**| Missing | Missing | `NOT_APPLICABLE` | Missing | Missing | **MISSING** | No Synopsys DesignWare I²C controller driver, no I2C-HID, no ACPI GPIO routing. |
| **Internal Laptop PS/2 Trackpad**| `PASS_QEMU` | Partial | `PASS_QEMU` | Partial | Partial | **PARTIAL** | Basic i8042 aux mouse packet parsing functional; multi-touch gestures unsupported. |
| **Intel 82540EM Ethernet NIC** | `PASS_QEMU` | Legacy Card | `NOT_APPLICABLE` | Legacy Card | Legacy Card | **QEMU_ONLY** | Intel 82540EM (PCI 8086:100E) driver fully operational in QEMU; modern PCIe NICs need e1000e/igb. |
| **Modern Gigabit PCIe (e1000e)**| Untested | Modern NIC | `NOT_APPLICABLE` | Modern NIC | Modern NIC | **MISSING** | Intel I217/I218/I219/I225 PCIe NICs require extended register sets not in 82540EM. |
| **Wi-Fi / 802.11 Wireless** | Untested | Missing | `NOT_APPLICABLE` | Missing | Missing | **MISSING** | No 802.11 MAC/PHY stack, no Intel/Realtek/Broadcom wireless drivers, no WPA. |
| **Intel HD Audio (HDA)** | Untested | Modern Audio| `NOT_APPLICABLE` | Modern Audio| Modern Audio| **MISSING** | Zero 64-bit audio drivers exist. Legacy SB16/AC'97 in 32-bit BIOS only. |
| **Native GPU Acceleration** | Untested | Missing | `NOT_APPLICABLE` | Missing | Missing | **MISSING** | No DRM/KMS, no hardware 2D/3D acceleration; displays use software blit to GOP. |
| **Hardware TRNG (RDRAND/RDSEED)**| `PASS_QEMU` | Supported | `NOT_APPLICABLE` | IvyBridge+ | Zen+ | **PHYSICAL_TEST_PENDING** | CPUID discovery verified in QEMU `-cpu max`; software fallback active on base CPU. |

## 2. Platform Status Legend

- **`IMPLEMENTED`**: Fully designed, implemented, tested, and actively functioning in the kernel.
- **`PARTIAL`**: Partially implemented (foundations exist, but specific features, modes, or drivers are missing).
- **`MISSING`**: Zero code exists in the current 64-bit kernel architecture.
- **`QEMU_ONLY`**: Implemented specifically for QEMU emulated hardware (e.g. Intel 82540EM PCI device).
- **`PHYSICAL_TEST_PENDING`**: Tested and fully working in QEMU virtualized environment, awaiting validation on real physical hardware silicon.
- **`NOT_APPLICABLE`**: Technology does not apply to the specific target platform or boot mode.
