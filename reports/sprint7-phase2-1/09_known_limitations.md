# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 09
# Known Limitations, Boundary Conditions & Physical Hardware Scope

## 1. Scope & Execution Environment

All verification and hardening activities in Sprint 7 Phase 2.1 were executed in an emulated UEFI Long Mode environment using QEMU (`qemu-system-x86_64`) with OVMF firmware (`/usr/share/ovmf/OVMF.fd`). 

In compliance with testing directives, host physical disks, firmware NVRAM, and bare-metal configurations were strictly protected and left unmodified. Consequently, all physical platform checks carry the explicit classification `NOT_TESTED_PHYSICAL`.

## 2. Documented Architectural Limitations

### 2.1 AML Parsing Limitations
1. **Targeted Bytecode Scope**: The current AML parser only extracts static `Name(\_S5, Package(...))` objects. Systems requiring dynamic `Method(\_S5, 0)` evaluation (e.g., proprietary enterprise server firmware requiring runtime AML interpretation) cannot evaluate `_S5` dynamically.
2. **OpRegion Execution**: ELSEA OS does not execute AML `OperationRegion` or `Field` definitions. Hardware power sequences requiring embedded controller handshake methods (`_PTS`, `_GTS`) are not invoked.

### 2.2 Generic Address Space Support
1. **System Memory (MMIO)**: FADT tables specifying MMIO registers for `PM1a_CNT_BLK` or `RESET_REG` are detected, but MMIO access requires dynamic kernel page table mapping which is scheduled for Sprint 7 Phase 4. Currently, MMIO power blocks cause S5 support to be gracefully disabled (`s5_supported = 0`).
2. **Embedded Controller (EC) & SMBus**: Address spaces 3 and 4 in GAS structures are rejected as unsupported.

### 2.3 Physical Hardware Variations
1. **Non-Standard Reset Vectors**: Certain legacy or proprietary chipsets do not implement standard PCI 0xCF9 or 8042 reset pulses. On such hardware, the kernel falls back to processor triple fault.
2. **Physical Firmware SMM Modes**: On physical hardware with locked SMI configurations, entering S5 may require platform-specific SMI handshakes that require vendor-specific initialization.

## 3. Boundary & Error Handling Summary

| Condition | Kernel Response | Safety State |
|---|---|---|
| Truncated FADT Table | Return `-1`, clear FADT valid flag | Safe (Defaults disabled) |
| Bad FADT Checksum | Return `-3`, reject table | Safe (Defaults disabled) |
| Missing `_S5` Package | Return `-2`, set `s5_supported = 0` | Safe (Shutdown prevented) |
| Out-of-Range `SLP_TYPx` | Return `-3`, set `s5_supported = 0` | Safe (Register corruption prevented) |
| Storage Flush Error | Log error, abort shutdown with `-EIO` | Safe (Filesystem preserved) |
| Repeated Shutdown Call | Intercept in state machine, return `-EBUSY` | Safe (Race condition prevented) |
| Unsupported GAS Space | Rejection flag set, fall back to safe tier | Safe (Errant bus cycles prevented) |
