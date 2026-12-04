# Known issues and pending work

1. **SMP runtime failure:** The post-fix 2-CPU QEMU run reaches userspace, then raises exception 0xD and halts with `[PAGING] FATAL: TLB shootdown acknowledgement timed out.` Investigate before claiming SMP stability.
2. **QEMU matrix incomplete:** Final-image 1 CPU and 4 CPU runs are pending. The final-image matrix currently has 0/3 passing configurations.
3. **Compiler warnings:** The clean isolated build log contains 82 warning lines; classify and address verified issues.
4. **Behavior tests missing:** Memory management, fork/exec/wait/exit/reclamation, shared memory, user-buffer validation, IPC, and scheduler behavior need focused runtime tests. Boot startup messages alone do not validate these behaviors.
5. **GitHub Actions trigger gap:** `integration/kernel-stability` is not in the workflow's push trigger list. A PR to `main` runs the build workflow; QEMU is conditional or available on the listed `phase-1/kernel-stability` branch/manual dispatch with `run_qemu_tests=true`.

## Preserved user files

The branch update excludes and leaves untouched the tracked deletions `hello.elf` and `initrd/hello.elf`, along with the untracked 2,480-byte `tore -- write_raw_video.pyq`. The in-place worktree was not cleaned or reset.

