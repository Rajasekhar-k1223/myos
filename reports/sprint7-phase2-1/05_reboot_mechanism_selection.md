# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 05
# Hardware Reboot Mechanism Selection Hierarchy, Validation & Rationale

## 1. Executive Summary

Platform reboot on x86-64 hardware requires negotiation between firmware-defined registers and legacy chipset mechanisms. ACPI Specification 2.0 introduced the `RESET_REG` mechanism in FADT to provide an architectural reset descriptor. However, diverse PC hardware across generations (UEFI virtual machines, modern x86 servers, older bare-metal chipsets) requires a strictly prioritized reset hierarchy.

This report documents the 5-tier reboot selection hierarchy implemented and audited in ELSEA OS Sprint 7 Phase 2.1.

## 2. Prioritized Reboot Hierarchy

```
Priority 1: FADT RESET_REG
  │  Criteria: FADT Flags bit 10 set (RESET_REG_SUP = 1)
  │            X_RESET_REG is valid System I/O or System Memory GAS
  │            Width == 8, Value == RESET_VALUE
  │  Action: Write RESET_VALUE to RESET_REG.address
  │
  ├──► [If unsupported or fails]
  ▼
Priority 2: Approved Chipset Fallback (PCI Reset Port 0xCF9)
  │  Criteria: x86 platform standard (ICH/PCH, AMD Southbridge, QEMU PIIX4/Q35)
  │  Action: outb(0xCF9, 0x02) -> delay -> outb(0xCF9, 0x06) (Hard reset)
  │
  ├──► [If unsupported or fails]
  ▼
Priority 3: Legacy PS/2 8042 Keyboard Controller Pulse
  │  Criteria: Legacy i8042 controller present
  │  Action: Poll status port 0x64 until input buffer empty -> outb(0x64, 0xFE)
  │
  ├──► [If unsupported or fails]
  ▼
Priority 4: CPU Triple Fault (LIDT with NULL descriptor)
  │  Criteria: Terminal processor reset mechanism
  │  Action: lidt [0, 0]; int3
  │
  ├──► [If all mechanisms fail]
  ▼
Priority 5: Terminal CLI / HLT Loop
     Action: cli; hlt in an infinite loop
```

## 3. Audit & Safety Hardening in Phase 2.1

### 3.1 Strict Address Space & Width Validation
- Prior to writing to `RESET_REG`, the kernel validates that the Generic Address Structure specifies an approved space:
  - `ACPI_GAS_SPACE_SYSTEM_IO` (1)
  - `ACPI_GAS_SPACE_SYSTEM_MEMORY` (0)
  - `ACPI_GAS_SPACE_PCI_CONFIG` (2)
- Unsupported spaces (e.g. Embedded Controller or SMBus) are rejected without issuing I/O or memory operations.
- The bit width is enforced to 8 bits. Arbitrary 32-bit or 64-bit writes are prevented.

### 3.2 Explicit Logging of Selected Mechanism
In compliance with audit requirements, the kernel records the selected reboot mechanism and its architectural rationale to serial output during initialization:

```
[POWER64] Subsystem initialized. S5 Support: YES (PM1a=0xb004 [Space 1, Width 16], TYPa=0, TYPb=0), Reset: YES (Method 3)
[POWER64] Selected Reboot Mechanism: Approved Chipset Fallback (PCI Port 0xCF9, Rationale: Standard x86 PCH/ICH Reset Controller)
```

In QEMU OVMF UEFI, `RESET_REG` is not asserted in the default FADT table (`reset_supported: NO`), prompting the kernel to cleanly select Priority 2 (PCI 0xCF9).

## 4. Verification Results

| Audit Check ID | Verification Item | Expected Behavior | Result | Classification |
|---|---|---|---|---|
| HARDEN-RESET-SEL-01 | Mechanism Selection Logging | Port 0xCF9 selected & rationale logged | PASSED | PASS_QEMU |
| HARDEN-LIVE-RB-01 | Live System Reboot | Cold reboot via PCI 0xCF9 | PASSED | PASS_QEMU |
| HARDEN-SYS-RB-01 | Reboot Syscall Privilege | UID 0 required; UID 1000 rejected | PASSED | PASS_QEMU |
