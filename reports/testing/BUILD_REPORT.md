# Build report

**Run date:** 2026-12-04  
**Branch / base commit:** `integration/kernel-stability` / `ffdacfe505a9ff38d85e3cc4df34eb5d2523c7ba`

## Result

**Build passed in an isolated temporary clone.** The existing Ubuntu 26.04.1 WSL distribution was made usable and the repository's Makefile toolchain dependencies were installed. The actual project working tree was not built in-place because its tracked `hello.elf` files are already deleted and must remain preserved.

Executed in `/tmp/elsea-kernel-validation-ffdacfe`:
- `make clean && make all`: passed.
- Follow-up incremental `make all` after the final ELF loader fix: passed.
- Compiler: GCC 15.2 with the Makefile's `-m32` flags; host GCC builds the kernel's 32-bit freestanding objects. No `i686-elf-gcc` requirement appears in this repository build.
- Other verified tool versions: Make 4.4.1, NASM 3.01, QEMU 10.2.1, GRUB 2.14, xorriso 1.5.6, mtools 4.0.49, Python 3.14.4.
- Clean build log: `/tmp/elsea-kernel-build.log`; it contains 82 lines with `warning:`.

The final build succeeded after source declaration fixes and an ELF loader critical-section fix. The latter disables local interrupts/preemption while the loader temporarily uses the new user CR3, preventing a timer context switch from restoring the kernel CR3 mid-load. This fix has not resolved all SMP runtime behavior.

## Build inputs and preservation

The isolated clone fetched the pinned LVGL submodule revision and applied the repository patch. This only changed the temporary clone; the root workspace's LVGL placeholder was not altered.

No `make clean` was run in the user working tree. The existing deletions of `hello.elf` and `initrd/hello.elf` and untracked `tore -- write_raw_video.pyq` were preserved.

## Reproduction

From a working Linux checkout with repository submodules available:

```sh
make clean
make all
```

Review any generated warnings and confirm intended generated-file effects before running `make clean` in a checkout containing user data.

