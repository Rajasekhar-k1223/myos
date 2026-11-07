# ELSEA OS Sprint 5 Phase 7: SATA Port Discovery & Link Management

## 1. Port Iteration
The HBA iterates through ports $p = 0..31$, skipping unimplemented ports where `(PI & (1 << p)) == 0`.

## 2. Link Detection (PxSSTS)
- Reads Serial ATA Status register (`PxSSTS`):
  - `DET` (bits 3:0): Device Detection. Value `0x03` indicates physical communication established (PHY ready).
  - `IPM` (bits 11:8): Interface Power Management. Value `0x01` indicates link is in active power state.
  - `SPD` (bits 7:4): Current Interface Speed:
    - `0x1`: Generation 1 (1.5 Gbps)
    - `0x2`: Generation 2 (3.0 Gbps)
    - `0x3`: Generation 3 (6.0 Gbps)

## 3. Device Signature (PxSIG)
Differentiates attached hardware types:
- `0x00000101`: Standard SATA hard disk / SSD.
- `0xEB140101`: SATAPI optical device.
- `0xC33C0101`: Enclosure Management Bridge (SEMB).
- `0x96690101`: Port Multiplier.

Only standard SATA disks (`0x00000101`) advance to block device registration.
