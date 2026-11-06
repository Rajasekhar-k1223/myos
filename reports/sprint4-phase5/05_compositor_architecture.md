# ELSEA OS – Sprint 4 Phase 5 Report 05: Compositor Architecture

## 1. Executive Summary

This report documents the architectural design and implementation of the userspace desktop compositor for ELSEA OS (`x86_64`). The compositor runs as a Ring 3 process (`/bin/desktop64.elf`), executing above the native x86-64 microkernel.

---

## 2. Architectural Model

ELSEA OS adopts an integrated userspace window-management and compositor model:
- **Zero-Copy Double Buffering**: Rather than performing multiple full-screen blits through a complex IPC chain, the compositor maintains the application scene graph in Ring 3 and renders dirty regions directly to the kernel presentation interface.
- **Microkernel Privilege Separation**:
  - Ring 0 provides low-level primitives: framebuffer blitting (`SYS_GFX_PRESENT`), event queue access (`SYS_GET_EVENT`), and task management (`SYS_YIELD`, `SYS_SLEEP`).
  - Ring 3 executes all user interface rendering, widget state management, z-ordering, dragging, window decors, and styling.
- **Fail-Safe Supervision**:
  - The compositor process is started as a child of PID 1 (`/sbin/init.elf`).
  - If the compositor terminates or faults, PID 1 reaps the exit status and can cleanly restart the graphical environment.

---

## 3. Compositor Loop (`desktop_main`)

The compositor main loop implements a non-blocking event-driven pipeline:
```c
while (1) {
    /* 1. Poll kernel input events and dispatch to LVGL drivers */
    desktop_poll_events();

    /* 2. Run LVGL internal timers and handle animations */
    lv_timer_handler();

    /* 3. Update top-bar status indicators (clock, memory stats) */
    desktop_update_status();

    /* 4. Yield CPU slice to avoid busy waiting */
    sys_sleep(10);
}
```

---

## 4. Compositor Security and Isolation
Because the compositor runs entirely in Ring 3:
1. Paging protections prevent corrupt compositor state from writing to kernel memory or other processes.
2. Even if a malformed application event occurs, hardware memory protection traps the fault within userspace, keeping the kernel alive.
3. User events (keystrokes, mouse clicks) are sanitized before being passed to window objects.

