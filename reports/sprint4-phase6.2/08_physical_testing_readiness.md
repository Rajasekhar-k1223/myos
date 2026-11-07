# Physical Testing Readiness & Hardware Prerequisites (Sprint 4 Phase 6.2)

## 1. Safety Boundary Enforcement
In strict compliance with Sprint 4 Phase 6.2 instructions:
- **Zero physical writes were executed during this audit.**
- No internal SATA, NVMe, or host Windows partitions were accessed or modified.
- No USB flash drive was flashed.

## 2. Outstanding Prerequisites for Physical Bare-Metal Validation
Before authorized physical deployment can commence in a subsequent phase:

### 2.1 Hardware Platform Criteria
1. **Target Motherboard**: Standard x86-64 motherboard with UEFI 2.3.1+ firmware implementation (AMI Aptio, InsydeH2O, Phoenix, or Tianocore).
2. **Display Connection**: HDMI, DisplayPort, or internal eDP panel supporting standard 1280x800, 1280x720, or 1920x1080 resolution.
3. **Storage Medium**: Dedicated removable USB 2.0 / USB 3.0 flash drive (8 GB minimum) dedicated solely to testing.
4. **Firmware Settings**:
   - Secure Boot: **DISABLED** (ELSEA OS uses an unsigned development bootloader).
   - Fast Boot / Intel RST / RAID: **DISABLED / AHCI or IDE mode**.
   - Legacy USB Support: **ENABLED** (ensures USB HID keyboard and mouse are forwarded via i8042 PS/2 controller emulation).

### 2.2 Host Flashing Checklist
1. Query `lsblk -d -o NAME,SIZE,MODEL,TRAN,RM` to confirm external USB bus (`TRAN=usb`) and removable media flag (`RM=1`).
2. Verify target device node is NOT `/dev/nvme*` or host root device.
3. Require operator interactive confirmation typing full device path.
4. Flash `elseaos-2.0.0-rc1-x86_64-uefi.img` using `dd bs=4M conv=fsync`.
5. Run readback SHA-256 verification on the first 256 MiB.

---

## 3. Recommended Next Phase
- **Sprint 5 Phase 1: Authorized Bare-Metal UEFI Deployment & Hardware Interaction Certification**.
