# QEMU boot test results

## Final image tests

**Final-image CPU configurations passed: 0 of 3.** The 2-CPU run was executed after the ELF loader fix, reached userspace initialization, then failed with exception 0xD and a TLB shootdown acknowledgement timeout. The 1-CPU and 4-CPU final-image runs have not been completed.

| Configuration | Result | Evidence |
|---|---|---|
| 1 CPU | Pending | No post-fix final-image result |
| 2 CPUs | Failed | Reached userspace; exception 0xD, then `[PAGING] FATAL: TLB shootdown acknowledgement timed out. Halting.`; QEMU was terminated at the 60-second timeout (exit 124) |
| 4 CPUs | Pending | No post-fix final-image result |

Before the ELF loader fix, an earlier 1-CPU run satisfied the workflow's boot checkpoint gate but later showed page faults; earlier 2/4 CPU runs failed to create the userspace init process. Those runs are historical and are not counted as final-image passes.

The isolated test checkout was `/tmp/elsea-kernel-validation-ffdacfe`. QEMU serial logs and exit code files reside under its `test-logs/` directory. The workflow accepts timeout exit 124 only when all checkpoints are present, but exit 124 alone does not mean a test passed. The post-fix dual CPU run did not pass because of the explicit fatal kernel error.

## Remaining checks

Run the final image at 1 and 4 CPUs, capture logs and codes, and debug the 2-CPU TLB shootdown failure. Do not mark SMP stable until all configurations pass and the fatal issue is resolved.

