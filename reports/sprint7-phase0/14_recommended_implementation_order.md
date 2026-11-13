# ELSEA OS – Sprint 7 Phase 0: Recommended Implementation Order

## 1. Sequencing Principles & Architecture Gates

To guarantee zero regression of existing storage, networking, and desktop subsystems while steadily building platform capabilities, development in Sprint 7 must proceed in strictly gated, dependency-ordered phases:

```
+---------------------------------------------------------------------------------+
| Recommended Implementation Roadmap                                              |
+---------------------------------------------------------------------------------+
| Phase 1: Native Device Manager & Hardware Inventory Service (Low Risk / Core)    |
| Phase 2: ACPI S5 Soft Shutdown & Power Control (Low Risk / High Utility)        |
| Phase 3: Intel High Definition Audio (HDA) Controller & DMA Stream Engine       |
| Phase 4: Native Audio Service, Software Mixer & Desktop Media Integration        |
| Phase 5: Per-CPU Data Infrastructure & SMP Pre-Requisite Hardening              |
| Phase 6: SMP AP Core Startup, INIT-SIPI Sequence & Multi-Core Scheduling       |
| Phase 7: I²C Host Controller Driver (Synopsys DesignWare / Intel LPSS)          |
| Phase 8: I²C-HID Touchpad Driver & Precision Trackpad Gesture Integration       |
| Phase 9: Full-Stack Platform Integration, Stress Certification & RC-1 Packaging |
+---------------------------------------------------------------------------------+
```

## 2. Phase-by-Phase Execution Plan

### Phase 1: Native Device Manager (`devmgr64`)
- **Objective**: Establish centralized device tree and driver registry.
- **Scope**:
  - Implement `devmgr64.c` and `devmgr64.h`.
  - Populate tree during PCI enumeration.
  - Wrap existing drivers (e1000, NVMe, AHCI, xHCI) with `driver_register()` without modifying operational internals.
  - Implement system call `SYS_DEV_INFO` and user-space CLI utility `/bin/hwinfo64.elf`.
- **Exit Criteria**: `hwinfo64` lists all system buses, PCI devices, BARs, and driver states.

### Phase 2: ACPI S5 Soft Shutdown & System Power Control
- **Objective**: Implement clean, controlled power-off and system reboot.
- **Scope**:
  - Implement pattern-scanner for `\_S5` in DSDT or parse PM1a/b control blocks.
  - Implement `acpi64_poweroff()` and `acpi64_reboot()` via FADT `RESET_REG`.
  - Add system call `SYS_POWER_CONTROL`.
  - Hook desktop "Shut Down" and "Reboot" buttons to clean shutdown sequence (unmount filesystems, flush disks, assert S5).
- **Exit Criteria**: User clicking "Shut Down" powers off QEMU cleanly.

### Phase 3: Intel High Definition Audio (HDA) Controller Driver
- **Objective**: Hardware initialization and DMA playback stream engine.
- **Scope**:
  - PCI probe for class 0x04, subclass 0x03.
  - Map HDA MMIO BAR0.
  - Reset controller and initialize CORB and RIRB command rings.
  - Query codec nodes (Audio Function Group, DAC, Pin Widgets).
  - Allocate 2-entry Buffer Descriptor List (BDL) and cyclic PCM DMA buffer.
- **Exit Criteria**: Test tone (440 Hz sine wave) synthesized and played cleanly through QEMU HDA duplex codec.

### Phase 4: Audio Service, Software Mixer & User-Space Integration
- **Objective**: Application-facing audio interface and desktop media player.
- **Scope**:
  - Implement kernel audio ring buffer and multi-channel software mixer.
  - Add syscalls `SYS_AUDIO_WRITE`, `SYS_AUDIO_CONTROL`, `SYS_AUDIO_INFO`.
  - Implement desktop volume applet and native WAV sound player.
- **Exit Criteria**: Desktop plays startup sound and user application streams audio with zero buffer underflows.

### Phase 5: Per-CPU Infrastructure & Locking Hardening
- **Objective**: Lay prerequisite data structures for multi-core execution.
- **Scope**:
  - Audit all global tables and wrap critical sections with interrupt-safe spinlocks (`pushf; cli; spin_lock; ...; popf`).
  - Allocate per-CPU GDT, TSS, and IST interrupt stacks.
  - Configure `IA32_GS_BASE` for per-core `cpu_data_t`.
- **Exit Criteria**: Single-core kernel operates with full locking active without deadlocks.

### Phase 6: SMP AP Core Startup & Multi-Core Scheduling
- **Objective**: Boot Application Processors into 64-bit Long Mode.
- **Scope**:
  - Assemble 16-bit real-mode trampoline at physical 0x8000.
  - Execute Local APIC INIT-SIPI-SIPI sequence.
  - Transition AP cores to Long Mode, load per-core GDT/TSS, and enter AP idle loop.
  - Implement TLB shootdown IPI vector (0xFE).
  - Enable multi-core preemptive scheduling.
- **Exit Criteria**: QEMU `-smp 4` brings all 4 cores online; CPU utilization distributed across cores.

### Phase 7: I²C Host Controller Driver
- **Objective**: Low-level I²C bus communication.
- **Scope**:
  - Implement driver for Synopsys DesignWare I²C MMIO controller (PCI IDs for Intel LPSS / AMD).
  - Implement standard 100 kHz / 400 kHz read/write bus transactions.
- **Exit Criteria**: I²C bus probe detects slave devices.

### Phase 8: I²C-HID Touchpad Driver
- **Objective**: Native laptop trackpad input.
- **Scope**:
  - Implement Microsoft I2C-HID protocol stack.
  - Parse HID descriptors using existing `hid_parser.c`.
  - Route multi-touch packet coordinates into `input64.c`.
- **Exit Criteria**: Physical/emulated I²C trackpad moves desktop cursor and clicks.

### Phase 9: Full Platform Integration & Certification Audit
- **Objective**: Regression testing across all sprints, performance benchmarking, release packaging.
- **Scope**: Full 16-report certification suite, PCAP captures, desktop screenshot, SHA-256 staging.
