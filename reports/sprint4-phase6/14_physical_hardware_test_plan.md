# Physical Hardware Test Plan & Future Validation Checklist (Sprint 4 Phase 6)

## 1. Safety Principles & Scope
This test plan defines the exact verification procedure required before certifying ELSEA OS on physical x86 bare-metal hardware.
**Safety Rule**: Physical validation must only take place on dedicated, non-critical test systems using removable USB media. Never modify, repartition, or write bootloaders to internal drives containing primary operating systems (e.g. host Windows NVMe drives).

## 2. Hardware Test Platform Requirements
1. **CPU**: 64-bit x86-64 processor supporting Long Mode, SSE2, and NX/XD bit.
2. **Firmware**: UEFI 2.3.1+ (x86_64) firmware implementation (e.g. AMI Aptio, InsydeH2O).
3. **Display**: Standard monitor connected via HDMI, DisplayPort, or eDP supporting standard 1280x800 or 1920x1080 resolution.
4. **Input**: USB Keyboard and Mouse connected with UEFI "Legacy USB Support" (i8042 emulation) enabled in BIOS/UEFI setup.
5. **Storage**: Dedicated USB Flash Drive (8 GB+) or secondary SATA SSD configured in IDE/Compatibility mode.

---

## 3. Physical Test Execution Sequence

### Phase 1: Removable Media Flashing
1. On a preparation workstation, write the release image to a target removable USB drive:
   ```bash
   sudo dd if=elseaos-2.0.0-rc1-x86_64-uefi.img of=/dev/sdX bs=4M conv=fsync status=progress
   ```
2. Verify partition tables via `fdisk -l /dev/sdX` to confirm ESP (Partition 1) and EXT2 (Partition 2).

### Phase 2: Firmware Boot & GOP Discovery
1. Power on physical machine, enter UEFI Boot Menu (e.g. F11 / F12).
2. Select UEFI USB device.
3. Verify `BOOTX64.EFI` banner appears on physical display.
4. Verify GOP linear framebuffer initialization without screen tearing or resolution distortions.

### Phase 3: Kernel Initialization & Hardware Interactivity
1. Verify serial or screen output from `kernel64.bin`.
2. Verify PMM detects total physical installed memory.
3. Verify PS/2 keyboard and mouse respond to movement and keypresses.
4. Verify desktop compositor initializes and presents 5 active windows.

### Phase 4: Cold Reboot & Persistence Check
1. Power cycle physical test machine.
2. Verify on-disk boot count increment.
3. Perform offline `e2fsck -fn` on another system to verify filesystem integrity.

