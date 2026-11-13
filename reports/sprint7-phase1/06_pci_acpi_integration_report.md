# ELSEA OS – Sprint 7 Phase 1: Engineering Report 06
# PCI & ACPI Subsystem Integration Report

## 1. Non-Destructive Hardware Enumeration

During kernel initialization (`kmain64.c`), hardware discovery is performed by existing modules:
1. `acpi64_init()` locates the Root System Description Pointer (RSDP) and parses tables (MADT, FADT, HPET).
2. `pci64_init()` and `pci64_enumerate()` scan all PCI buses (0..255) using standard I/O ports `0xCF8` / `0xCFC` (and ECAM if available), building a static device list (`pci64_get_device()`).
3. Hardware drivers (such as `e1000`, `nvme`, `ahci`, `xhci`) probe and initialize their respective controllers.

Once these subsystems have completed their hardware setup, `devmgr64_populate_from_system()` is invoked. Rather than re-initializing hardware or re-enumerating PCI buses, `devmgr64` consumes the pre-discovered hardware inventory and populates the unified registry.

## 2. ACPI Subsystem Node Registration

`devmgr64` queries `acpi64_get_status()`. If valid ACPI tables are present:
- Creates a device node named `acpi0` under parent `root0`.
- Bus Type: `BUS_TYPE_SYSTEM`
- Device Class: `DEV_CLASS_SYSTEM`
- State: `DEV_STATE_ACTIVE`
- Driver: `acpi64`
- Description: `"ACPI 2.0+ Root Subsystem"`

## 3. CPU Core Platform Nodes

Queries processor count and bootstrap processor status:
- Creates device node `cpu0` under parent `root0`.
- Bus Type: `BUS_TYPE_PLATFORM`
- Device Class: `DEV_CLASS_SYSTEM`
- State: `DEV_STATE_ACTIVE`
- Driver: `cpu_core`
- Description: `"Bootstrap Processor (BSP Core 0)"`

## 4. Discovered PCI Devices

For each discovered device in `pci64_get_device(i)`:
- Formats unique bus location name: `pciBB:DD.F` (e.g. `pci00:03.0`).
- Translates PCI Class Code (`0x01` -> Storage, `0x02` -> Network, `0x03` -> Display, `0x06` -> Bridge, `0x0C` -> Serial Bus).
- Decodes all configured BARs (`pd->bars[b].size_bytes > 0`) and registers them as `RES_TYPE_BAR` resources.
- Reads standard PCI Interrupt Line register (offset `0x3C`) and registers active vectors as `RES_TYPE_IRQ` resources.
- Dispatches device node to `devmgr64_match_and_bind()`.
