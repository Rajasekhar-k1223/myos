# ELSEA OS – Sprint 7 Phase 1: Engineering Report 14
# Cryptographic Artifact Manifest & Hashes

## 1. Release Artifacts & Checksums

The following cryptographic SHA-256 hashes represent the exact binary artifacts produced in Sprint 7 Phase 1:

| Artifact File | Size (Bytes) | SHA-256 Hash |
| :--- | :--- | :--- |
| `kernel64.bin` | 268,288 | `0f824d6debe327226ad929c2e10771beb12006d8975e402d1d5722561670eaaf` |
| `kernel64.elf` | 321,496 | `d0d8ff2483363a27fd1d965f44d21fce7e8a9f6698c2c97d195c251c22d6376e` |
| `src/uefi/BOOTX64.EFI` | 280,064 | `8a64a669efcd3d8e41f1b5612c7dd9beeae4535bf3815ba7cb0b6a34a676e1a0` |
| `uefi_disk.img` | 268,435,456 | `310e80fb108d8efb3aa8cfc4e8edb9914ec5a204880ad6c32fb941083780cb84` |
| `hwinfo.elf` | 42,912 | `baf4a211b9c856054a808ea259aa2e30393bded8dbd6253961f2b7b84a293187` |
| `test_devmgr64.elf` | 48,160 | `6658b66f0e833a4c68f945cec0b145e58a74b39f10baf852f542390c36d549e7` |
| `desktop64.elf` | 1,489,280 | `6e90647c82aa929f1dfe93e1ee07c0b7864c9c9142a13b0de80531ee1eba2430` |
| `initrd64.tar` | 3,845,120 | `65175534c1085b129c55195f9a2b16db6bbfd81e960de47ed55c480fc07b1db5` |
| `reports/sprint7-phase1/evidence/uefi_desktop_sprint7_p1.png` | 92,204 | `6bab8d38301f8b31210732bbd682697fa7d47e609ef92b0d74918edabf3289f9` |

## 2. Source Code Inventory

New and modified files in Sprint 7 Phase 1:
- `src/arch/x86_64/devmgr/device64.h`: Bus origins, classes, 9 lifecycle states, transition validation rule engine.
- `src/arch/x86_64/devmgr/device_resource64.h`: MMIO, IRQ, DMA, BAR resource definitions and overlap helper.
- `src/arch/x86_64/devmgr/driver64.h`: `device_driver_t` registration interface.
- `src/arch/x86_64/devmgr/devmgr64.h`: Global device registry definitions and API prototypes.
- `src/arch/x86_64/devmgr/devmgr64.c`: Device registry, lifecycle state machine, resource arbitration, driver wrappers, and in-kernel verification.
- `src/arch/x86_64/kernel/syscall64.h` & `syscall64.c`: Syscalls 47, 48, 49, 50 implementation.
- `src/arch/x86_64/kernel/kmain64.c`: Device manager initialization, population, self-test, and inventory display.
- `src/user64/libelsea64.h` & `libelsea64.c`: User library wrappers for devmgr syscalls.
- `src/user64/hwinfo.c`: Standalone Ring 3 hardware information utility.
- `src/user64/test_devmgr64.c`: Standalone Ring 3 verification suite.
- `src/user64/sh64.c`: Added `hwinfo` command to shell diagnostics.
- `src/user64/init64.c`: Added automated launch of `test_devmgr64.elf`.
- `src/user64/gui/desktop64.c`: Added 7th application window `s_win_devmgr` (Device Manager).
- `Makefile`: Added compilation rules and image targets.
- `test_sprint7_phase1_devmgr.py`: Automated 33-item test harness.
