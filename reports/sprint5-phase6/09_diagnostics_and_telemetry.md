# ELSEA OS Sprint 5 Phase 6: NVMe Hardware Diagnostics & Telemetry

## 1. Diagnostic Banner Output
The native NVMe driver outputs a formatted banner upon initialization:

```
================================================================================
                     ELSEA OS Native NVMe Storage Diagnostic                   
================================================================================
  Controller Model:        QEMU NVMe Ctrl
  Serial Number:           NVME0001
  Firmware Revision:       8.2.2
  PCI Vendor / Subsystem:  0x1B36 / 0x1AF4
  IEEE OUI Identifier:     00-54-52
  Total Namespaces:        1
  Admin Queue Depth:       64 entries (SQ/CQ)
  I/O Queue Depth:         64 entries (SQ/CQ)
  Security Policy:         READ-ONLY ENFORCED (Physical writes rejected)
--------------------------------------------------------------------------------
  Namespace ID:            1 (Active)
  Total LBA Blocks:        131072
  Logical Block Size:      512 bytes
  Usable Capacity:         64 MiB
================================================================================
```

## 2. Telemetry Fields
- Model, serial, and firmware versions trimmed of trailing spaces.
- Dynamic queue depth reporting.
- Explicit notification of READ-ONLY enforcement.
- LBA block geometry and calculated capacity in GiB/MiB.
