# Kernel and process test results

This report separates observed boot assertions from behavior-level tests.

| Area | Result | Evidence / gap |
|---|---|---|
| Physical memory manager | Boot assertion observed; deeper tests pending | QEMU logs include the PMM frame allocation/free and contiguous-run self-test pass message |
| Paging | Startup observed; SMP failure remains | Paging enabled checkpoint observed; 2-CPU run later hit a TLB shootdown acknowledgement timeout |
| Kernel heap | Initialization observed; allocation stress untested | Kernel heap initialized checkpoint observed |
| Copy-on-write | Not validated | No dedicated successful runtime test |
| Fork/process creation | Not validated | No focused fork/reclamation assertions recorded |
| ELF loading | Partially verified | Fix allowed init task to reach userspace in the post-fix 2-CPU run; the run then failed |
| Exec/process replacement | Not validated | No dedicated runnable test recorded |
| Waitpid | Not validated | No dedicated runnable test recorded |
| Exit/resource reclamation | Not validated | No dedicated runnable test recorded |
| Shared-memory mapping | Not validated | No dedicated runnable test recorded |
| User-buffer validation | Not validated | No dedicated runnable test recorded |
| TLB shootdown/SMP synchronization | Failed on 2 CPUs | Fatal acknowledgement timeout after userspace initialization |
| Scheduler/context switching | Startup observed; behavior incomplete | Scheduler-active checkpoint appears in boot logs; no focused scheduler stress test |
| Pipe IPC | Not validated | Test source/target exists, but no result is recorded for this run |

Repository test sources include `src/test_pipe.c`, `src/test_direct.c`, and `src/coreutils/test_ttf.c`. They do not constitute a comprehensive kernel memory/process suite.

## Needed next

Complete final-image single- and four-CPU runs, resolve the dual-CPU TLB shootdown issue, then add/run targeted tests for the unvalidated areas.

