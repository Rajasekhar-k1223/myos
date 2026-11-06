# ELSEA OS – Sprint 4 Phase 3 Report
# Known Limitations & Explicit Scope Boundaries

## 1. Intentional Scope Exclusions

In accordance with Sprint 4 Phase 3 instructions, the following subsystems were deliberately excluded from this phase and are slated for subsequent implementation phases:

1. **64-Bit ELF Loader & Userspace Processes (Sprint 4 Phase 4):**
   - The native 64-bit kernel currently executes purely in Ring 0.
   - ELF64 executable loading, user address space mapping, task context switching to Ring 3, and userspace process launching (e.g. `/bin/init64.elf`) will be implemented in Sprint 4 Phase 4.
2. **64-Bit Syscall ABI (Sprint 4 Phase 4):**
   - The AMD64 `syscall`/`sysret` instruction interface and MSR setup (`IA32_STAR`, `IA32_LSTAR`, `IA32_FMASK`) are reserved for Phase 4.
3. **LVGL v8 Desktop Compositor for x86-64 (Sprint 4 Phase 5):**
   - In-kernel framebuffer text/graphics console (`fbconsole64`) was used for diagnostic output. The complete userspace graphical environment and window manager port belong to Sprint 4 Phase 5.
4. **Advanced Storage Protocols (Future Sprints):**
   - Storage access is currently implemented for Primary IDE ATA PIO. Native AHCI (SATA) and NVMe (PCIe) drivers will be added in subsequent driver sprints.
5. **Indirect Block Pointers in EXT2:**
   - The current 64-bit EXT2 driver directly supports direct blocks (`i_block[0..11]`, up to 12 KiB per file for 1KB block sizes). Single/double/triple indirect blocks for multi-megabyte userland files will be expanded alongside the package manager.
6. **Network, Audio, Bluetooth, USB xHCI:**
   - Reserved for post-desktop phases.

## 2. Hardware Constraints

- Hardware testing currently validated under QEMU OVMF x86-64 with Primary Master IDE virtual drive. Physical hardware deployment requires either Legacy CSM BIOS mode (fully supported via certified RC-1) or UEFI systems exposing standard ATA/IDE compatibility.

