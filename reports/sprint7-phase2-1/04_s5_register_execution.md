# ELSEA OS – Sprint 7 Phase 2.1: Engineering Report 04
# ACPI S5 Register Execution, SMI ACPI Enable & Power Transition Sequence

## 1. Executive Summary

This report documents the architectural sequence used by ELSEA OS to transition the machine from working state (G0/S0) to Soft Off (G2/S5). The transition follows ACPI Specification 2.0+ Section 7.3.4, executing register writes in strict sequence to avoid race conditions or firmware lockups.

## 2. Power State Register Definition

The ACPI Power Management 1 Control Register (`PM1x_CNT`) is a 16-bit register laid out as:

```
Bit(s)  Name       Description
-------------------------------------------------------------
0       SCI_EN     Selects whether interrupts route to SCI or SMI
1       BM_RLD     Bus Master Reload
2       GBL_RLS    Global Release
3-8     Reserved   Reserved
9       SLP_TYPx   Sleep Type bit 0 (part of 3-bit field bits 10-12)
10-12   SLP_TYPx   Sleep Type: 3-bit field extracted from \_S5
13      SLP_EN     Sleep Enable bit: writing 1 initiates transition
14-15   Reserved   Reserved
```

## 3. Quiescence & Transition Execution Pipeline

The final execution pipeline in `power64_shutdown()` proceeds through the following verified stages:

```
[User / Syscall UID 0] sys_power_shutdown()
          │
          ▼ Stage 1: Mutual Exclusion Gate (atomic state check)
          │
          ▼ Stage 2: Storage Quiesce (fs_probe64_flush_all)
          │          └─► If flush fails: ABORT and return -EIO (-5)
          │
          ▼ Stage 3: Network & Driver Detach
          │          ├─► Close sockets & connections
          │          ├─► e1000_quiesce() (Clear RCTL/TCTL, mask IMC)
          │          └─► devmgr64_detach_all() (DEV_STATE_STOPPED)
          │
          ▼ Stage 4: Cache Flush & Memory Barrier
          │          └─► wbinvd (Write-Back and Invalidate Cache)
          │
          ▼ Stage 5: ACPI SMI Enablement (if required)
          │          └─► If (SMI_CMD != 0 && ACPI_ENABLE != 0 && !(inw(PM1a) & SCI_EN)):
          │                  outb(SMI_CMD, ACPI_ENABLE)
          │                  Wait for SCI_EN == 1
          │
          ▼ Stage 6: ACPI PM1 Control Write
          │          ├─► val = (SLP_TYPa << 10) | (1 << 13)
          │          ├─► outw(PM1a_CNT_BLK, val)
          │          └─► If (PM1b present): outw(PM1b_CNT_BLK, (SLP_TYPb << 10) | (1 << 13))
          │
          ▼ Stage 7: Emulator Fallback / Terminal Halt
                     ├─► outw(0x604, 0x2000) (QEMU poweroff fallback)
                     └─► cli; hlt (Infinite terminal halt loop)
```

## 4. Safety Guarantees in Phase 2.1

1. **Storage Protection Gate**:
   - Any failure during block buffer writeback halts the poweroff immediately. Physical storage is never powered down with unflushed cache lines.
2. **Network DMA Quiescence**:
   - Prevents PCI bus master write transactions from corrupting memory after page tables or physical allocator structures are modified.
3. **Double-Detach Prevention**:
   - Device nodes already in `DEV_STATE_STOPPED` are ignored by `devmgr64_detach_all()`, ensuring deterministic idempotency.

## 5. Live Execution Evidence

From QEMU serial execution logs (`reports/sprint7-phase2-1/evidence/serial_shutdown.log`):
```
[POWER64] Initiating graceful ACPI system shutdown (S5)...
[POWER64] [1/4] Storage buffers flushed successfully.
[POWER64] [2/4] Quiescing network sockets and protocol endpoints...
[E1000] Quiescing Intel e1000 controller DMA engines...
[E1000] Controller DMA engines stopped and interrupts masked.
[POWER64] [3/4] Quiescing registered hardware device drivers...
[POWER64] [3/4] Detached 1 device drivers (0 warnings recorded).
[POWER64] [4/4] Flushing CPU caches (wbinvd)...
[POWER64] Transitioning platform to ACPI S5 Soft Off (PM1a=0xb004)...
[ACPI64] Executing ACPI S5 Soft-Off transition...
```
QEMU exited cleanly on ACPI S5 trigger.
