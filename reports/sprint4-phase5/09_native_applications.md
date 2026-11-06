# ELSEA OS – Sprint 4 Phase 5 Report 09: Native Desktop Applications

## 1. Executive Summary

This report documents the four native applications integrated into `/bin/desktop64.elf`.

---

## 2. Integrated Application Suite

### 2.1 Terminal (`app_terminal_create`)
- **Purpose**: Provides an interactive graphical terminal emulator running in userspace.
- **Components**:
  - Scrollable monospace text display area.
  - Command input box supporting interactive typing.
  - Built-in command interpreter executing commands directly (`help`, `ls`, `cat`, `uname`, `clear`, `exit`).
  - Capable of invoking standalone ELF64 binaries via `sys_exec`.

### 2.2 File Manager (`app_file_manager_create`)
- **Purpose**: Graphical browser for the persistent EXT2 root filesystem (`/`).
- **Components**:
  - Address bar displaying current working path (`/`, `/bin`, `/etc`, `/sbin`, `/home`).
  - Directory list item view showing filenames, file sizes, and directory badges.
  - Interactive navigation: double-clicking a directory changes path; clicking a file displays file information.

### 2.3 System Settings (`app_settings_create`)
- **Purpose**: System configuration and preference management.
- **Components**:
  - Tabbed settings interface:
    - *Display*: Screen resolution, refresh rate info, theme selection (Dark / Light / High Contrast).
    - *System*: Hostname display (`elseaos`), CPU architecture (`x86_64`), Boot mode (`UEFI + GOP`).
    - *Storage*: Partition table type (`GPT`), filesystem mount (`/dev/sda2 on / type ext2`).

### 2.4 System Monitor (`app_sysmon_create`)
- **Purpose**: Real-time performance monitoring and process accounting.
- **Components**:
  - Process table listing active tasks (PID 1 `init.elf`, PID 2 `desktop64.elf`, etc.).
  - Memory meter bar displaying PMM frame allocation and physical RAM usage.
  - Uptime counter and kernel interrupt frequency telemetry.

