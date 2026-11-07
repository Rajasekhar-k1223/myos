# ELSEA OS Sprint 5 Phase 7: HBA Initialization & Reset Sequence

## 1. Capabilities & Version Verification
- Reads `CAP` (Host Capabilities):
  - Number of Ports: `(CAP & 0x1F) + 1`
  - Number of Command Slots: `((CAP >> 8) & 0x1F) + 1`
  - 64-bit Addressing Support: `(CAP & (1 << 31)) != 0`
  - Native Command Queuing (NCQ): `(CAP & (1 << 30)) != 0`
- Reads `VS` (AHCI Version): Major in bits 31:16, Minor in bits 15:0.
- Reads `PI` (Ports Implemented): 32-bit bitmask defining physical ports implemented by the silicon.

## 2. BIOS/OS Handoff (BOHC)
If `CAP2` indicates BIOS/OS handoff is supported (`bit 0` set):
- Set `BOHC.OOS = 1` (OS Owned Semaphore).
- Poll `BOHC.BOS == 0` within a bounded 25 ms timeout loop.

## 3. Bounded HBA Reset Sequence
1. Set `GHC.AE = 1` (AHCI Enable).
2. Set `GHC.HR = 1` (HBA Reset).
3. Poll `GHC.HR` until cleared to `0` by hardware (1000 ms timeout).
4. Assert `GHC.AE = 1` immediately following reset completion per AHCI specification.
