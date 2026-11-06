# Sprint 4 Phase 5 – Report 01: Native x86-64 Graphical Desktop & Compositor Architecture

## 1. Executive Summary

This document establishes the architecture for the native 64-bit graphical desktop environment of ELSEA OS. The desktop executes entirely in Ring 3 (user space) on the native x86-64 UEFI kernel, utilizing the certified persistent EXT2 root filesystem and the Light and Versatile Graphics Library (LVGL v8) embedded engine.

The system combines a window manager, compositor, desktop shell, top panel, dock/taskbar, application launcher, and four native utility applications into an integrated, memory-safe userspace process (`/bin/desktop64.elf`), supervised by PID 1 (`/sbin/init.elf`).

---

## 2. Complete System Architecture

```text
ELSEA OS – UEFI x86-64
│
├── UEFI Bootloader (BOOTX64.EFI)
│   ├── GOP Linear Framebuffer Discovery (1280x800x32 ARGB)
│   ├── Memory Map Handoff
│   └── Kernel64 Payload Relocation
│
├── Native x86-64 Kernel (Ring 0)
│   ├── GDT / IDT / TSS (DPL 0 & DPL 3 Selectors, Hardware Stack rsp0)
│   ├── Memory Management (PMM64 Frame Allocator & VMM64 4-Level Paging)
│   ├── Preemptive Scheduler (100 Hz PIT Channel 0, 20 ms Quantum)
│   ├── Process Manager (PCB Table, Process Isolation, PID Recycling)
│   ├── ELF64 Loader (W^X Enforcement, Segment Bounds, Zero-BSS)
│   ├── System Call Interface (Vector 128 / int $0x80 Gateway)
│   ├── VFS & Persistent EXT2 Filesystem (/dev/sda1)
│   │
│   ├── Graphics Subsystem
│   │   ├── GOP Hardware Linear Framebuffer Ownership
│   │   ├── Display Information (Resolution, Pitch, BPP, Pixel Format)
│   │   ├── Surface Bounds Validation (Active PML4 User Memory Checks)
│   │   └── Frame Presentation (SYS_GFX_PRESENT Kernel Blitter)
│   │
│   ├── Input Subsystem
│   │   ├── PS/2 Keyboard Driver (Scancode Translation, Modifiers)
│   │   ├── PS/2 Mouse Driver (Relative Packets, Clamped Coordinates)
│   │   └── Input Event Queue (Bounded Ring Buffer, SYS_GET_EVENT)
│   │
│   └── Kernel Debug Console (fbconsole64 & serial64 Fallback)
│
└── Ring 3 Userspace (DPL 3)
    ├── PID 1: /sbin/init.elf (Process Supervisor, Persistence Marker)
    │
    ├── Desktop Process: /bin/desktop64.elf
    │   ├── LVGL v8 Embedded GUI Engine
    │   ├── Graphics & Display Driver (GOP Frame Presentation)
    │   ├── Input Device Drivers (Pointer & Keypad via SYS_GET_EVENT)
    │   ├── Desktop Shell (Branded Wallpaper, Status Widgets)
    │   ├── Top Status Panel (Logo, Active Window Title, Clock, Memory)
    │   ├── Taskbar / Dock (Launcher, App Shortcuts, Window Indicators)
    │   ├── Compositor & Window Manager (Stacking, Dragging, Minimize, Close)
    │   └── Application Launcher Menu
    │
    ├── Native Applications (Modular Desktop Components)
    │   ├── Terminal (Embedded Shell, Command Output, Stdin)
    │   ├── File Manager (EXT2 Directory Navigation, File Viewer, VFS Ops)
    │   ├── Settings (Display Info, Theme Customization, /etc/elsea/desktop.conf)
    │   └── System Monitor (Real-Time Process Table, Uptime, Memory Stats)
    │
    └── Userspace Runtime
        ├── crt0_64.S (16-byte Stack Alignment, Entry Point)
        └── libelsea64 (Syscall Wrappers, Formatted IO, Memory Primitives)
```

---

## 3. Graphics Service & Frame Presentation Pipeline

To preserve the security boundaries verified in Sprint 4 Phase 4.1:
1. **Kernel Hardware Ownership**: The physical GOP linear framebuffer (`0x80000000` / `0xC0000000`) remains strictly owned by Ring 0 (`PAGE_USER = 0`). Userspace processes cannot directly manipulate hardware MMIO registers or raw physical video RAM.
2. **Userspace Render Surface**: The desktop process allocates its render buffer within its private userspace heap.
3. **Controlled Syscall Blitter (`SYS_GFX_PRESENT`)**:
   - The desktop process issues `sys_gfx_present(surface_buf, width, height, pitch)`.
   - The kernel validates that `surface_buf` is entirely mapped with `PAGE_USER` in the active PML4.
   - The kernel clips dimensions to the physical GOP screen bounds (`1280x800`).
   - The kernel safely copies pixel rows into the hardware framebuffer using optimized 64-bit quadword blitting.

---

## 4. Input Subsystem Architecture

1. **Kernel Hardware Drivers**:
   - PS/2 Keyboard on IRQ 1 (Vector 33) and PS/2 Mouse on IRQ 12 (Vector 44).
   - Mouse packets (3-byte standard PS/2) update absolute screen coordinates $(X, Y)$ clamped to $[0, \text{width}-1] \times [0, \text{height}-1]$ and track button states (Left, Right, Middle).
   - Keyboard scancodes translate into ASCII characters, control keys, and navigation keys.
2. **Kernel Event Queue**:
   - A thread-safe circular ring buffer stores input events (`elsea_input_event_t`).
3. **Syscall Gateway (`SYS_GET_EVENT`)**:
   - Syscall 23 (`SYS_GET_EVENT`) allows Ring 3 tasks to dequeue the next pending event.
4. **LVGL Input Drivers**:
   - `lvgl_port/` implements `indev_mouse_read()` and `indev_keypad_read()`, consuming events and translating them into LVGL pointer and keypad state structures.

---

## 5. Modularity & Future Multi-Process Roadmap

For this first milestone, the desktop shell, window manager, compositor, and initial applications run within `/bin/desktop64.elf` as modular components sharing the LVGL event loop.

In subsequent phases (Sprint 4 Phase 6), this architecture will cleanly partition into:
- `/bin/compositor64.elf`: Dedicated Wayland/Surface compositor process.
- `/bin/terminal64.elf`, `/bin/filemanager64.elf`, etc.: Independent client processes communicating with the compositor via kernel IPC message queues or shared surface mappings.

