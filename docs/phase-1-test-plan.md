# ELSEA OS Phase 1 test plan

This plan is for the development branch `phase-1/kernel-stability`. It separates artifact verification from runtime validation. Do not treat a successful compile or ISO creation as proof that the kernel boots correctly.

## Current development guardrails

- Keep all work on `phase-1/kernel-stability`; do not merge to `main` without explicit approval.
- QEMU boot and SMP smoke tests run automatically on pushes to `phase-1/kernel-stability`; a manual dispatch can also enable them.
- Bundled user applications are linked statically because the kernel currently rejects `PT_DYNAMIC`.
- Syscall output-buffer validation now resolves COW pages through the same reference-counted helper used by the page-fault path; fork/write and cross-CPU COW stress tests remain required.

## Stage A — verify the build artifact

1. Open the GitHub Actions workflow for the commit under test.
2. Confirm the normal build job is green:
   - 32-bit toolchain verification
   - kernel build
   - bundled static ELF32 verification
   - Multiboot2 kernel and ISO artifact verification
3. Download the `elseaos-iso` artifact from that successful workflow run.
4. Extract the artifact ZIP. The ISO is sparse/truncated to 2 GiB in the build, so ensure the extracted file has the expected size and is not a zero-byte file.
5. Keep the ISO and workflow run link together so failures can be traced to the exact commit.

## Stage B — emulator boot checks (after development freeze)

The CI workflow automatically runs 1-, 2-, and 4-vCPU boot smoke tests on every push to `phase-1/kernel-stability`. A manual dispatch can rerun them with `run_qemu_tests=true`. The workflow checks serial output for:
- PMM self-test completion
- paging initialization
- kernel heap initialization
- tasking initialization
- scheduler activation
- kernel GUI initialization
- the userspace init process is created and its Ring 3 entry point executes
- all APs online for multicore configurations

The test is a boot smoke test, not a complete process, filesystem, GUI, or driver test. Review and preserve the `qemu-serial-log` artifact.

For a local Linux build environment, `make run` starts the ISO with four virtual CPUs, a serial console, and emulated disk/network/audio devices. Use `make debug` for a GDB-stopped boot. Use these targets only in a disposable emulator environment; they do not write to a host disk unless you explicitly attach one.

## Stage C — spare x86 PC boot (after emulator checks)

1. Use a spare x86/x86-64 PC that supports legacy 32-bit protected mode. Do not use the primary work machine.
2. Back up the USB drive; writing the ISO will erase it.
3. Use an 8 GB or larger USB drive and a trusted ISO-writing utility. Select the extracted ELSEA OS ISO.
4. Boot from the USB using the firmware boot menu. Try the UEFI USB entry first; use legacy/CSM only if the firmware supports it and UEFI boot fails.
5. If the firmware blocks the unsigned bootloader, disable Secure Boot for this test device only. Restore the setting after testing.
6. Choose the ElseaOS GRUB entry. Do not run an installer or write to the internal disk during initial validation.
7. Record whether the boot reaches the kernel GUI, whether keyboard/mouse input works, and any visible error or freeze. Photograph the screen and note the machine CPU model, RAM, firmware mode, and commit SHA.

## Stage D — functional tests

Run these only after the basic boot passes. Record PASS/FAIL and attach serial output where available.

| Area | Test | Expected result |
|---|---|---|
| PMM | Allocate/free one frame; contiguous allocation | Counts return to baseline; invalid/double free does not change counts |
| Paging | Create and destroy a user address space | User mappings are released; shared kernel mappings remain |
| COW | Fork then write to a shared page in each process | Each process sees its own data; no stale writable translation |
| Scheduler | Run several CPU-bound and sleeping tasks | Tasks progress; no duplicate concurrent execution of one task |
| Process lifecycle | fork, child exit, waitpid before/after child exit | Parent waits only for its child and returns after exit |
| ELF | Spawn a valid static ELF32 and malformed ELF files | Valid static image starts; malformed/unsupported image is rejected cleanly |
| exec | Replace a process image, including a deliberately invalid image | Successful exec replaces address space; failed exec preserves old image |
| mmap/sbrk | Allocate, grow, shrink, exhaust memory | No overlap or wraparound; partial allocation is rolled back |
| Syscalls | Pass invalid, unmapped, supervisor, read-only and COW buffers | Invalid/read-only buffers are rejected; valid COW output buffers are privately resolved without modifying another process's page |
| SMP | Repeat scheduler, fork and COW tests with 2 and 4 CPUs | No AP startup hang, shootdown timeout or scheduler race |
| GUI | Keyboard, mouse, compositor and terminal | Input and window rendering remain responsive |

## Reporting results

For each test record:
- commit SHA and ISO workflow run
- CPU model, core count, RAM and BIOS/UEFI mode
- exact steps and result
- serial log or photo/video for failures
- whether the issue is reproducible

A build-only pass is not a runtime pass. Do not mark Phase 1 runtime validation complete until the emulator and spare-PC test stages have passed.
