# System Monitor Validation Report (Sprint 4 Phase 5.1)

## 1. Overview
The System Monitor application validates live system instrumentation, kernel statistics querying, process monitoring, and memory display under native x86-64 UEFI.

## 2. Monitored Metrics & Architecture Source

| Display Element | Source Data Mechanism | Sample Value Verified |
| :--- | :--- | :--- |
| **Kernel Architecture** | Kernel build identification | `x86-64 (UEFI Long Mode)` |
| **System Uptime** | `SYS_UPTIME` syscall | Dynamic tick counter (seconds) |
| **Display Resolution** | `SYS_GFX_INFO` syscall | `1280x800x32 (GOP RGB)` |
| **Running Tasks List** | `SYS_PS` syscall (process table query) | `[1] init64 (SLEEPING)`<br>`[2] desktop64 (RUNNING)` |
| **Memory Allocation** | PMM64 / VMM64 instrumentation | Total / Used physical pages & heap |

## 3. Real-Time Refresh Cycle
- Uses LVGL timer callback (`sysmon_timer_cb`) running every 1000ms.
- Invokes `sys_ps(&proc_info)` non-blockingly to refresh process status table.
- Dynamically repopulates the process list table without memory leaks or UI jitter.
- Verified that spawning child processes (such as test suites or sub-tasks) reflects accurately in the active process table.

