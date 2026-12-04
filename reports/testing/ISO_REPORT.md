# ISO report

## Result

The ISO was generated successfully in the isolated temporary checkout:

- Path: `/tmp/elsea-kernel-validation-ffdacfe/elsea.iso`
- Logical size: **2,147,483,648 bytes (2 GiB)**; sparse file, with approximately 66.9 MiB of ISO data allocated.
- Kernel: `elsea.bin` is ELF32 i386 and passed `grub-file --is-x86-multiboot2`.
- Static user programs: all 10 expected outputs passed ELF32 executable and static-link metadata checks.
- ISO inspection confirmed boot files and initrd assets including `hello.elf`, `bin/init.elf`, `logo.bmp`, `font.ttf`, and `elsea_bg.bmp`.

The ISO was built and verified in `/tmp/elsea-kernel-validation-ffdacfe`, not in the project worktree. This preserved the user's existing deleted ELF files.

## Verification performed

The artifact verification script checks the expected static ELF32 binaries, Multiboot2 kernel header, ISO presence, boot directory, and selected initrd contents. See `verify_artifacts.sh`. The build log is `/tmp/elsea-kernel-build.log` and contains 82 compiler warning lines.

The ISO has booted in QEMU with 2 CPUs, but the run failed after userspace initialization on exception 0xD and a TLB shootdown acknowledgement timeout. See `QEMU_TEST_RESULTS.md`.

