# ELSEA OS – Sprint 5 Phase 9: Report 08
# AHCI SATA Storage Validation & Modern Platform Status

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems Covered:** AHCI HBA Controller, SATA Ports, ATA DMA Commands, Physical Platform Status  

---

## 1. Executive Summary

This report documents the status and verification of the native 64-bit AHCI SATA driver in ELSEA OS:
1. **Driver Capabilities:** Discovers PCI AHCI controllers, resets HBA, configures Command Lists and Received FIS structures, detects attached SATA drives, issues `IDENTIFY DEVICE`, and performs synchronous `READ DMA EXT` operations.
2. **Physical Platform Status:** On modern mobile Intel Core Ultra (Arrow Lake / Meteor Lake) computers, legacy SATA controllers are **physically omitted** by Intel and laptop OEMs in favor of pure PCIe NVMe.
3. **Hardware Verdict:**
   - Simulated/QEMU Hardware: **PASS** (18/18 tests passed).
   - Physical Target Computer: **NOT PRESENT** (Graceful bypass verified).

---

## 2. AHCI Driver Architecture (`ahci64.c`)

### 2.1 Controller Discovery & Capabilities
- **PCI Class:** Class `0x01` (Mass Storage), Subclass `0x06` (Serial ATA), Prog-IF `0x01` (AHCI 1.0).
- **ABAR MMIO:** Reads BAR5 (`ABAR`), maps uncached MMIO window.
- **Capabilities (CAP, GHC, PI):**
  - Reads Ports Implemented bitmask (`PI`).
  - Reads Host Capabilities (`CAP`) and Interface Version (`VS`).
  - Asserts `GHC.AE = 1` (AHCI Enable).
  - Performs bounded HBA reset (`GHC.HR = 1`).

### 2.2 Port Configuration & DMA Memory
- **Port Memory Allocations:**
  - Command List: 1024 bytes (32 Command Headers x 32 bytes, 1KB aligned).
  - Received FIS: 256 bytes (256-byte aligned).
  - Command Table: 128 bytes + PRDT array (128-byte aligned).
- **Physical Link Detection:**
  - Reads `PxSSTS.DET` (Device Detection). Value `3` indicates physical device present and link established.
  - Reads `PxSSTS.IPM` (Interface Power Management). Value `1` indicates active state.
  - Reads link speed: Gen 1 (1.5 Gbps), Gen 2 (3.0 Gbps), or Gen 3 (6.0 Gbps).

### 2.3 Command Processing & Block Read
- **ATA IDENTIFY DEVICE (Opcode 0xEC):**
  - Reads 512-byte identify buffer.
  - Decodes byte-swapped ASCII model name, serial number, and firmware revision.
  - Decodes 48-bit LBA sector count and sector size (512 bytes).
- **ATA READ DMA EXT (Opcode 0x25):**
  - Constructs PRDT entry with physical bounce buffer.
  - Programs Command Header with write flag `0` and PRDT length `1`.
  - Sets `PxCI` bit 0 to issue command and polls completion with bounded timeout.
- **Read-Only Enforcement:**
  - `ahci64_write()` unconditionally returns `BLOCK_ERR_READONLY (-5)`.

---

## 3. Physical Hardware Validation Status

| Hardware Environment | AHCI Controller Status | Observed Behavior | Test Status |
| :--- | :--- | :--- | :--- |
| **QEMU Virtual Hardware** | Discovered at `0:5.0` (Vendor `0x8086`, Device `0x2922`) | Full driver initialization, port 0 enumerated, drive `ahci0` registered, GPT/EXT2 read | **PASS (QEMU ONLY)** |
| **Physical Intel Core Ultra 7 255H** | **Physically Not Present** (Intel 800-series mobile platform omits SATA) | PCI scan of Class `0x010601` finds 0 devices. Driver logs notice and exits cleanly without panic | **NOT PRESENT (Gracefully Bypassed)** |

---

## 4. Coexistence & Graceful Degradation

- When AHCI is present alongside NVMe, both controllers operate concurrently without interrupt, MMIO, or DMA contention (`STOR-17`).
- When AHCI is absent, the system boots normally, prioritizing NVMe storage (`STOR-12`, `AHCI-17`).
- When both NVMe and AHCI are absent, the system retains the embedded RAM disk (`initrd.tar`) as root filesystem (`STOR-14`).
