# ELSEA OS – Sprint 5 Phase 1: Report 06
# NVMe & AHCI Storage Driver Gap Audit

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems:** NVM Express (NVMe 1.4/2.0), Serial ATA AHCI (Advanced Host Controller Interface)  
**Priority Rank:** **Priority 3 (NVMe)** & **Priority 4 (AHCI)**  
**Target Hardware:** Intel Core Ultra 7 255H with M.2 PCIe Gen 4x4 NVMe SSD  

---

## 1. Executive Summary

ELSEA OS currently mounts its persistent root filesystem via `src/arch/x86_64/storage/storage_ata64.c`, which interacts with legacy IDE controller ports `0x1F0-0x1F7`. Because modern mobile laptops lack IDE controllers, bringing up the persistent root filesystem on bare metal requires a modern mass storage driver.
On the Intel Core Ultra 7 255H platform, **NVMe is the primary storage medium**. AHCI SATA controllers are rarely installed on modern ultraportable laptops. Therefore, NVMe constitutes Priority 3, with AHCI retained as Priority 4 for desktop or legacy testing.

---

## 2. NVMe Architectural Readiness Analysis

The repository contains an existing 32-bit driver in `src/nvme.c` and storage abstraction in `src/storage/storage_nvme.c`.

### 2.1 Component Gap Matrix (NVMe)

| Subsystem Component | 32-Bit Implementation (`src/nvme.c`) | Native 64-Bit Target (`nvme64.c`) | Gap / Action Required |
| :--- | :--- | :--- | :--- |
| **PCI Discovery** | `pci_get_device_by_class(0x01, 0x08, 0x02)` | `pci64_find_class(0x01, 0x08, 0x02)` | **Port to `pci64`** |
| **BAR0 Address** | Reads 32-bit BAR0 (`offset 0x10`) | Reads 64-bit BAR0 (`offset 0x10` + `0x14`) | **Critical (Support BAR > 4GB)** |
| **MMIO Mapping** | 32-bit `paging_map_page()` identity | 64-bit `vmm64_map_mmio()` | **Map BAR into higher half** |
| **Admin Queues** | 64-byte ASQ, 16-byte ACQ (Depth: 4) | 64-byte ASQ, 16-byte ACQ (Depth: 16) | **Allocated from `pmm64`** |
| **Doorbell Register** | `0x1000 + ((2*Q + CQ)*stride)` | Same architecture, 64-bit pointers | **Fully portable** |
| **Identify Controller**| **Omitted** (Assumed default parameters) | Issues Opcode `0x06` to verify sector size | **Add Identify Controller** |
| **Identify Namespace** | **Omitted** (Assumed NSID 1, 512B sectors) | Issues Opcode `0x06` (CNS=0) for capacity/LBA | **Add Identify Namespace** |
| **I/O Queues** | Opcode `0x01` (Create CQ), `0x05` (Create SQ) | Opcode `0x01`, `0x05` with 64-bit DMA addrs | **Expand DMA addresses** |
| **Read / Write (PRP)** | Single PRP1 entry for 4KB buffers | PRP1 + PRP2 list for multi-sector I/O | **Implement multi-sector PRPs** |
| **Block Device Layer** | `storage_nvme_read()` / `write()` | Registers into `src/shared/block/block_device.c` | **Register as `/dev/nvme0n1`** |

### 2.2 PRP (Physical Region Page) Entry Handling
- In NVMe, memory transfers are defined by Physical Region Page entries.
- For transfers up to 4 KiB, only `PRP1` is needed (holds physical buffer address).
- For transfers up to 8 KiB, `PRP1` points to the first page and `PRP2` points directly to the second page.
- For transfers $> 8 \text{ KiB}$, `PRP2` points to a PRP List page containing a continuous array of 64-bit physical page pointers.
- In 64-bit mode, all PRP entries are native 64-bit physical memory addresses.

---

## 3. AHCI Architectural Readiness Analysis

The repository contains an existing 32-bit driver in `src/ahci.c` and `src/storage/storage_ahci.c`.

### 3.1 Component Gap Matrix (AHCI)

| Subsystem Component | 32-Bit Implementation (`src/ahci.c`) | Native 64-Bit Target (`ahci64.c`) | Gap / Action Required |
| :--- | :--- | :--- | :--- |
| **PCI Discovery** | Class `0x010601` (SATA AHCI) | `pci64` class `0x010601` | **Port to `pci64`** |
| **ABAR (BAR5)** | Reads 32-bit BAR5 | Reads 64-bit BAR5, maps via `vmm64_map_mmio` | **Gap: VMM mapping** |
| **HBA Capabilities** | Reads CAP register (Ports, Command Slots) | Reads CAP, enables AHCI mode (`GHC.AE=1`) | **Fully portable** |
| **Port Rebase** | Allocates 1KB Command List, 256B FIS | Allocates 64-bit DMA buffers via `pmm64` | **Set `CLBU` and `FBU` hi regs** |
| **Command Table** | Command Header + PRDT (Physical Region) | 64-bit PRDT Data Base Address (`DBA`, `DBAU`) | **Set 64-bit DBAU registers** |
| **Block Device Layer** | Direct sector read/write | Registers into `block_device.c` as `/dev/sda` | **Compatible** |

---

## 4. Safe Storage Driver Phasing & Persistence Strategy

```mermaid
flowchart TD
    Initrd_Boot["Boot from Initrd Archive (Read-Only Memory)"] --> PCI_Probe["pci64 Enumerate Storage Devices"]
    PCI_Probe --> NVMe_Check{"NVMe Controller Detected?"}
    NVMe_Check -->|Yes| NVMe_Init["Initialize nvme64 (Read-Only Mode)"]
    NVMe_Check -->|No| AHCI_Check{"AHCI Controller Detected?"}
    AHCI_Check -->|Yes| AHCI_Init["Initialize ahci64 (Read-Only Mode)"]
    AHCI_Check -->|No| Fallback["Remain in Initrd Recovery Mode"]

    NVMe_Init --> Test_Read["Read Partition Table (GPT/MBR)"]
    AHCI_Init --> Test_Read
    Test_Read --> EXT2_Mount["Mount EXT2 Partition as /mnt/root"]
    EXT2_Mount --> Verify_Root["Verify /etc/hostname & File Integrity"]
    Verify_Root --> Pivot_Root["Pivot Root to Persistent Disk"]
```

### Safety Rules for Storage Bring-Up:
1. **Strictly Read-Only During Initial Probing:** The initial driver implementation will support only NVMe Opcode `0x02` (Read). Opcode `0x01` (Write) will be explicitly disabled until read verification passes 100% of integration checks.
2. **GPT Partition Header Verification:** The driver must inspect the GPT header at LBA 1 and verify partition UUIDs before mounting, preventing accidental access to host operating system partitions (e.g. Windows BitLocker / NTFS partitions).
