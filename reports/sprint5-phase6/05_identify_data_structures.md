# ELSEA OS Sprint 5 Phase 6: Controller & Namespace Identification

## 1. Identify Controller (`CNS = 0x01`, `NSID = 0`)
Command submitted to Admin Queue with opcode `0x06`:
- **Model Number (`mn`)**: 40 ASCII characters. Padded with spaces, trimmed to null-terminated string.
- **Serial Number (`sn`)**: 20 ASCII characters.
- **Firmware Revision (`fr`)**: 8 ASCII characters.
- **Vendor / Subsystem ID (`vid`, `ssvid`)**: 16-bit PCI identifiers.
- **IEEE OUI Identifier (`ieee`)**: 3-byte unique identifier.
- **Number of Namespaces (`nn`)**: 32-bit count of active namespaces.

## 2. Identify Namespace (`CNS = 0x00`, `NSID = 1`)
Command submitted to Admin Queue with opcode `0x06`:
- **Namespace Size (`nsze`)**: 64-bit total block capacity.
- **Formatted LBA Size (`flbas`)**: Bits 3:0 index into the `lbaf` array.
- **LBA Format Support (`lbaf`)**:
  - `lbads`: Logical block size power of two ($2^{\text{lbads}}$).
  - Common values: 9 (512 bytes) or 12 (4096 bytes).
- **Usable Capacity Calculation**:
  $$\text{Capacity Bytes} = \text{nsze} \times (1 \ll \text{lbads})$$
