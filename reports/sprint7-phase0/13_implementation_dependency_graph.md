# ELSEA OS – Sprint 7 Phase 0: Implementation Dependency Graph

## 1. Architectural Inter-Dependency Overview

Subsystems in a monolithic, high-performance kernel cannot be implemented in arbitrary order. Foundational hardware abstraction layers, memory primitives, and bus enumeration mechanisms must precede complex device drivers.

The dependency flowchart below maps out the exact technical prerequisite relationships:

```mermaid
flowchart TD
    subgraph Foundation["Tier 0: Existing Stable Primitives"]
        PMM["PMM64 / VMM64<br/>(Page Mapping, MMIO)"]
        DMA["DMA64<br/>(Contiguous < 4GB)"]
        PCI["PCI64<br/>(ECAM & Port I/O)"]
        ACPI_TAB["ACPI64 Tables<br/>(MADT, FADT, MCFG)"]
        IOAPIC["IOAPIC64 / APIC64<br/>(Interrupt Routing)"]
        INPUT_CORE["Input64 Core<br/>(Unified Event Queue)"]
        HID_PARSE["HID Report Parser<br/>(hid_parser.c)"]
    end

    subgraph Tier1["Tier 1: Infrastructure & Central Registry"]
        DEVMGR["Device Manager (devmgr64)<br/>Central Tree & Driver Registry"]
        ACPI_PWR["ACPI S5 Shutdown Engine<br/>(FADT PM1a/b & S5 Scan)"]
        PER_CPU["Per-CPU Infrastructure<br/>(Per-Core GDT, TSS, Stacks)"]
    end

    subgraph Tier2["Tier 2: Device Drivers & Multi-Core"]
        HDA["Intel HD Audio (HDA)<br/>(PCI MMIO, CORB/RIRB, BDL)"]
        SMP_BOOT["SMP Multi-Core Startup<br/>(Trampoline, INIT/SIPI, IPI)"]
        I2C_CTRL["I2C Host Controller Driver<br/>(DesignWare MMIO Engine)"]
    end

    subgraph Tier3["Tier 3: Advanced Input & Multimedia"]
        AUDIO_SVC["Kernel Audio Service & Mixer<br/>(Syscalls 44-46, Multi-Channel)"]
        I2C_HID["I2C-HID Touchpad Driver<br/>(Precision Trackpad Protocol)"]
        SMP_SCHED["Multi-Core Scheduler<br/>(Per-CPU Runqueues, Work Steal)"]
    end

    subgraph Tier4["Tier 4: User-Space Integration"]
        GUI_DEVMGR["Desktop Device Manager Applet"]
        GUI_AUDIO["Desktop Volume & Media Player"]
        GUI_TRACK["Touchpad Gestures & Pointer Speed"]
    end

    %% Dependencies
    PMM & VMM & PCI --> DEVMGR
    ACPI_TAB --> ACPI_PWR
    PMM & IOAPIC & ACPI_TAB --> PER_CPU

    DEVMGR & PCI & DMA & IOAPIC --> HDA
    PER_CPU --> SMP_BOOT
    DEVMGR & PCI & VMM --> I2C_CTRL

    HDA --> AUDIO_SVC
    I2C_CTRL & INPUT_CORE & HID_PARSE --> I2C_HID
    SMP_BOOT --> SMP_SCHED

    DEVMGR --> GUI_DEVMGR
    AUDIO_SVC --> GUI_AUDIO
    I2C_HID --> GUI_TRACK
```

## 2. Dependency Analysis by Platform Pillar

### Pillar 1: Device Manager (`devmgr64`)
- **Prerequisites**: `pci64`, `vmm64`, `heap64`.
- **Enables**: Standardized driver binding for all subsequent drivers (HDA, I²C, e1000e).
- **Risk Level**: Low. Can be introduced non-disruptively alongside existing drivers.

### Pillar 2: Intel High Definition Audio (HDA)
- **Prerequisites**: `pci64`, `dma64`, `ioapic64`, `vmm64`.
- **Enables**: Native 64-bit audio playback, desktop notification chimes, multimedia player.
- **Risk Level**: Moderate. HDA hardware operates independently of storage and networking; failure or timeout in audio stream will not crash or stall the OS.

### Pillar 3: ACPI S5 Soft Shutdown & Power
- **Prerequisites**: `acpi64`, `vmm64`.
- **Enables**: Clean desktop "Shut Down" and "Restart" actions without requiring physical power-button hold.
- **Risk Level**: Low. Executed strictly at the termination of the OS lifecycle.

### Pillar 4: Symmetric Multiprocessing (SMP)
- **Prerequisites**: `apic64`, `gdt64`, `vmm64`, `spinlock64`, comprehensive kernel locking audit.
- **Enables**: Multi-threaded execution, concurrent application scaling.
- **Risk Level**: Extremely High. Introducing multi-core execution prematurely can cause race conditions across storage, networking, and graphics data structures.

### Pillar 5: I²C & Internal Laptop Trackpads
- **Prerequisites**: `pci64`, `vmm64`, `input64`, `hid_parser.c`, Intel/AMD GPIO driver.
- **Enables**: Native trackpad support on physical modern laptops without external USB mouse.
- **Risk Level**: High. Complex dependency on chipset GPIO pin mapping and ACPI `_CRS` parsing.
