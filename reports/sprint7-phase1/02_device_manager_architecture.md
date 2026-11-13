# ELSEA OS – Sprint 7 Phase 1: Engineering Report 02
# Device Manager Architecture & Subsystem Boundaries

## 1. Architectural Overview

The native 64-bit Device Manager (`devmgr64`) serves as the centralized hardware registry and arbitration layer within ELSEA OS. It bridges hardware discovery mechanisms (PCI configuration space enumeration, ACPI fixed tables, CPUID processor feature detection) with device drivers and application-facing system calls.

```
 +-----------------------------------------------------------------------+
 |                     Ring 3 User-Space Applications                     |
 |   /bin/hwinfo.elf    /bin/test_devmgr64.elf    Desktop64 GUI (LVGL)   |
 +-----------------------------------+-----------------------------------+
                                     | System Calls: 47, 48, 49, 50
 +-----------------------------------v-----------------------------------+
 |                   Kernel System Call Dispatcher                       |
 |    sys_dev_get_count()  sys_dev_get_info()  sys_dev_get_resrc() ...   |
 +-----------------------------------+-----------------------------------+
                                     | Pointer Bounds & Privilege Checks
 +-----------------------------------v-----------------------------------+
 |              Unified Device Manager Subsystem (devmgr64)              |
 |  +-----------------------+ +---------------------+ +---------------+  |
 |  |    Device Registry    | |  Resource Arbitrator| | Driver Match  |  |
 |  | (128 Device Nodes)    | | (256 Resources)     | | (32 Drivers)  |  |
 |  +-----------------------+ +---------------------+ +---------------+  |
 |  +-----------------------------------------------------------------+  |
 |  |            9-State Lifecycle Validation Rule Engine             |  |
 |  +-----------------------------------------------------------------+  |
 +---------+--------------------+-------------------+--------------------+
           |                    |                   |
 +---------v--------+  +--------v-------+  +--------v-------+
 | PCI Subsystem    |  | ACPI Subsystem |  | Platform/CPU   |
 | (pci64_device_t) |  | (RSDP, MADT)   |  | (CPUID, LAPIC) |
 +---------+--------+  +--------+-------+  +--------+-------+
           |                    |                   |
 +---------v--------------------v-------------------v--------------------+
 |                       Registered Drivers                              |
 |   e1000 Gigabit NIC   NVMe Storage   AHCI SATA   xHCI USB   GOP FB    |
 +-----------------------------------------------------------------------+
```

## 2. Subsystem Components

### 2.1 Central Device Registry (`devmgr64.c`)
Maintains a contiguous, statically allocated table of up to 128 device nodes (`device_node_t`). Devices are assigned monotonically increasing unique 32-bit kernel identifiers starting from 1. The registry organizes devices into a hierarchical parent-child tree, where node #1 is the `root0` System Core Root Bus.

### 2.2 Resource Tracking & Conflict Arbitration Engine
Allocates and monitors up to 256 physical resources across 4 distinct categories:
- **MMIO**: Memory-Mapped I/O regions with 64-bit physical base addresses, byte length, and cache policy flags.
- **IRQ**: Interrupt vectors, Global System Interrupts (GSIs), trigger mode (edge vs. level), and polarity.
- **DMA**: Contiguous physical DMA buffers and ring buffers, tracking allocation size and bus-master status.
- **BAR**: PCI Base Address Registers (BAR0–BAR5), differentiating between 32-bit/64-bit MMIO and I/O ports.

The arbitrator detects overlapping ranges (`res_check_overlap()`), integer arithmetic overflows during range calculations (`base + length < base`), and unauthorized double-releases.

### 2.3 Driver Matching Engine
Standardizes driver registration via `device_driver_t`. During system startup or device hot-plug discovery, the engine iterates over registered drivers, executing driver `probe()` callbacks and scoring candidates. The driver with the highest positive match score is bound to the device node, advancing its state from `RESOURCES_ASSIGNED` to `DRIVER_MATCHED` and `INITIALIZING`.

### 2.4 Lifecycle State Validation Engine
Enforces valid transitions according to RFC and hardware engineering standards. Any attempt to jump out-of-order (such as transitioning from `ACTIVE` back to `DISCOVERED` without stopping) is immediately rejected with `-EINVAL`.
