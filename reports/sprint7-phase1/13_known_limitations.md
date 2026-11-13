# ELSEA OS – Sprint 7 Phase 1: Engineering Report 13
# Known Limitations & Hardware Boundary Disclosures

## 1. Scope Boundary Adherence

In strict adherence to the Sprint 7 Phase 1 requirements, the following capabilities were deliberately excluded from Phase 1:
- **No Symmetric Multiprocessing (SMP) Initialization**: The kernel continues operating on the Bootstrap Processor (BSP Core 0). Application Processors (APs) remain quiescent.
- **No ACPI Power State Transitions**: ACPI `_S5` shutdown, reboot, and sleep states were not introduced in Phase 1.
- **No Audio Subsystem Implementation**: Intel HDA / AC'97 sound drivers are deferred.
- **No I²C / SMBus Sensor Bus Integration**: Reserved for subsequent hardware phases.

## 2. Hardware IOMMU / VT-d Isolation Absence

- **Current State**: Device resource management and DMA buffer tracking are performed through **kernel software accounting**.
- **Limitation**: The system does not currently program an Intel VT-d (DMAR) or AMD-Vi IOMMU page table. Bus-master DMA devices possess the physical capability to issue requests to any physical address.
- **Security Implications**: All driver modules binding to devices with bus-mastering capabilities must be vetted, trusted kernel modules. Ring 3 user-space cannot directly program DMA hardware registers.

## 3. Dynamic Device Hot-Plugging

- **Current State**: The device registry enumerates all platform, bus, and peripheral devices during boot.
- **Limitation**: Dynamic PCI Express hot-plug interrupts and hot-remove event handling are not yet implemented. Connecting or removing hardware while the kernel is running requires a system restart.

## 4. Unbound Hardware Peripherals

PCI devices without matched drivers (e.g. host bridges, generic system peripheral controllers) report state `IDENTIFIED` and driver `UNBOUND`. They remain safe and quiescent without fallback drivers.
