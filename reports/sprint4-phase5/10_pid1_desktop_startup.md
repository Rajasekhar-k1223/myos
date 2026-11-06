# ELSEA OS – Sprint 4 Phase 5 Report 10: PID 1 Desktop Startup & Process Supervision

## 1. Executive Summary

This report documents the init process (`/sbin/init.elf`) integration with the graphical desktop environment in ELSEA OS (`x86_64`).

---

## 2. System Initialization Sequence

When the 64-bit kernel switches from the initial RAM disk (`initrd64.tar`) to the persistent EXT2 root filesystem:
1. The kernel spawns `/sbin/init.elf` as PID 1 in Ring 3.
2. PID 1 executes its startup routine:
   - Sets up initial environment variables and hostname (`elseaos`).
   - Ensures necessary directories exist (`/bin`, `/sbin`, `/etc`, `/etc/elsea`, `/var`, `/tmp`, `/home`).
   - Reads or provisions `/etc/elsea/desktop.conf` with default theme and resolution.
   - Updates the persistent boot counter in `/var/boot_count.txt`.
3. PID 1 spawns the graphical desktop environment:
   ```c
   int pid = sys_spawn("/bin/desktop64.elf");
   ```
4. If `/bin/desktop64.elf` is not found or fails to execute, PID 1 falls back to spawning the interactive 64-bit rescue shell `/bin/sh64.elf`.

---

## 3. Child Process Reaping & Fault Recovery

PID 1 enters its main supervisory event loop:
- Periodically calls `sys_wait(&status)` to reap terminated or faulted child processes, preventing zombie task accumulation.
- If `/bin/desktop64.elf` exits unexpectedly (due to an unhandled exception or user exit), PID 1 reaps the process and can automatically restart the desktop shell after a brief cooldown.
- Maintains continuous uptime and system stability across multiple user sessions.

