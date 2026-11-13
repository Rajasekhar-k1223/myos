# ELSEA OS – Sprint 7 Phase 2 Engineering Report 05
# ACPI System Reset & Controlled Multi-Tier Fallback Mechanism

## 1. Overview
System reboot requires a guaranteed transition back to platform firmware (UEFI POST/BDS) while ensuring all in-flight I/O operations are completed and no filesystem structures are corrupted. ELSEA OS implements a prioritized 5-tier reboot mechanism.

## 2. Five-Tier Reboot Architecture
The reset sequence progresses sequentially through the following tiers until the platform resets:

### Tier 1: FADT Firmware Reset Register
If the ACPI FADT provides a valid `RESET_REG` (with bit 2 set in `flags`), the kernel accesses the register according to its GAS address space:
- **System Memory (Space 0)**: 8-bit volatile write to mapped MMIO address.
- **System I/O (Space 1)**: `outb((uint16_t)gas.address, reset_val)`.
- **PCI Config (Space 2)**: PCI configuration mechanism #1 write at specified bus, device, function, register offset.

### Tier 2: PCI Reset Control Register (Port 0xCF9)
Standard PC architecture chipset reset mechanism (ICH/PCH/PIIX4/Q35):
- Port `0xCF9` (Reset Control Register).
- Value `0x02` (System Reset) followed by `0x06` (Full Cold Reset).
- Pulsing bit 2 (0x04) with bit 1 (0x02) forces a hardware cold restart.

### Tier 3: PS/2 8042 Keyboard Controller Pulse (Port 0x64)
Legacy fallback for IBM-compatible platforms:
- Wait for 8042 input buffer empty (Bit 1 of status port 0x64 is 0).
- Write pulse command `0xFE` to Command Port `0x64`, pulling CPU reset line low.

### Tier 4: CPU Triple Fault
Deliberate hardware fault generation:
- Load an empty, zero-limit Interrupt Descriptor Table (`lidt [0]`).
- Execute software interrupt `int $3` or `ud2`.
- The processor attempts to dispatch the exception, fails (generating a Double Fault), fails again, and trips a hardware Triple Fault, forcing motherboard reset.

### Tier 5: Safe Halt Loop
- If all reset mechanisms fail, execute `cli; hlt` in an infinite loop to prevent errant execution.

## 3. Live QEMU Execution Results
In QEMU OVMF, the FADT reset register address is 0, so the engine correctly selects **Tier 2 (PCI port 0xCF9)**:
```
[POWER64] Quiesce completed. Triggering hardware reboot sequence...
[POWER64] Triggering PCI chipset reset via port 0xCF9...
```
QEMU immediately executed a hardware reset, jumped to OVMF firmware initialization, and rebooted back into ELSEA OS Long Mode.
Post-reboot filesystem audit confirmed zero inconsistencies (`fsck.ext2` exit code 0).
