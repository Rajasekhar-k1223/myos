# Sprint 4 Phase 4.1 – Report 10: QEMU Stress & Performance Audit

## 1. Executive Summary

This report documents the performance metrics, multi-boot stability, and stress-test results obtained using QEMU with OVMF firmware.

---

## 2. Cold-Boot Multi-Cycle Stress Results

The automated test harness [`test_uefi_hardening.py`](file:///home/ubuntu/myos/test_uefi_hardening.py) executed 3 consecutive cold boot cycles of `uefi_disk.img`:

- **Cold Boot 1**: Initial boot from cold power state. Deployed kernel payload, mounted EXT2 root, completed all 7 in-kernel security test suites (Tests 01–07), launched `/sbin/init.elf` (PID 1), spawned `/bin/sh64.elf` (PID 2), executed all 13 builtin commands, and captured display screenshot. Duration: 8.01s. All 29 checks PASSED.
- **Cold Boot 2**: Reboot cycle to verify storage persistence. Preserved `/var/userspace_marker.txt` and `/var/audit/test.txt`. All 29 checks PASSED.
- **Cold Boot 3**: Final verification cycle. Completed clean shutdown. All 29 checks PASSED.

---

## 3. Measured Performance Metrics

| Metric | Measured Value | Measurement Context |
|---|---|---|
| OVMF Firmware + Bootloader Time | ~2.5 seconds | QEMU OVMF startup to `ExitBootServices` |
| Kernel Long-Mode Initialization | ~12 milliseconds | PMM64, VMM64, IDT64, ATA, and VFS initialization |
| EXT2 Persistent Root Transition | ~4 milliseconds | Probing LBA 133120, mounting root, syncing superblocks |
| Static ELF64 Process Creation | ~2 milliseconds | Allocating PML4, reading VFS image, mapping PT_LOAD |
| Context Switch Quantum | 20 milliseconds | 2 PIT Channel 0 ticks (100 Hz timer frequency) |
| System Memory Allocation | 30,409 free frames | 118 MiB available physical memory |
| Memory Leak After Stress Creation | 0 frames leaked | Verified before/after process allocation cycles |

