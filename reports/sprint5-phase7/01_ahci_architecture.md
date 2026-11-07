# ELSEA OS Sprint 5 Phase 7: AHCI SATA Storage Architecture

## 1. Overview
Sprint 5 Phase 7 introduces native x86-64 PCI AHCI (Advanced Host Controller Interface) 1.0–1.3 SATA host controller driver support to ELSEA OS.

The AHCI subsystem provides:
- High-performance Direct Memory Access (DMA) block transfers.
- Native SATA disk identification via `IDENTIFY DEVICE` (`0xEC`).
- Synchronous block read transfers via `READ DMA EXT` (`0x25`).
- Unified read-only block layer integration (`ahci0`..`ahciN`).
- Dynamic GPT partition discovery and EXT2 superblock verification.

## 2. Controller Architecture
The AHCI Host Bus Adapter (HBA) is structured around two memory-mapped register domains accessed via BAR5 (ABAR):
1. **Generic Host Control (GHC)**:
   - Base offset `0x00`..`0x2C`.
   - Manages global controller capabilities (`CAP`), reset (`GHC`), interrupt status (`IS`), implemented ports (`PI`), version (`VS`), and BIOS/OS handoff (`BOHC`).
2. **Port Control Registers**:
   - 32 port register windows located at `ABAR + 0x100 + (p * 0x80)`.
   - Manages physical SATA link state (`PxSSTS`), port status/command (`PxCMD`), task file data (`PxTFD`), port error register (`PxSERR`), and command issue (`PxCI`).
