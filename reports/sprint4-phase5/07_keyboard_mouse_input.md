# ELSEA OS – Sprint 4 Phase 5 Report 07: Keyboard & Mouse Input Subsystem

## 1. Executive Summary

This report describes the input architecture connecting x86-64 PS/2 hardware interrupts in Ring 0 to the userspace GUI event subsystem in Ring 3.

---

## 2. Kernel PS/2 Drivers (`ps2_64.c`)

### 2.1 Hardware Interrupt Handling
- **IRQ 1 (Vector 33)**: PS/2 Keyboard Interrupt Handler
  - Reads scancode from I/O port `0x60`.
  - Translates make/break scancodes to standard key events.
  - Enqueues event into the lockless circular buffer.
- **IRQ 12 (Vector 44)**: PS/2 Mouse Interrupt Handler
  - Collects standard 3-byte PS/2 packet:
    - Byte 0: Button states (Left, Right, Middle) and sign bits.
    - Byte 1: $\Delta X$ relative displacement.
    - Byte 2: $\Delta Y$ relative displacement.
  - Clamps cursor coordinates $(X, Y)$ within screen boundaries:
    $$0 \le X \le W - 1, \quad 0 \le Y \le H - 1$$
  - Enqueues updated mouse state into the circular buffer.

### 2.2 Kernel Circular Ring Buffer
The driver maintains a 256-entry FIFO ring buffer of `ps2_event_t`:
```c
typedef struct {
    uint8_t type;    /* 1 = Key, 2 = Mouse */
    uint16_t code;   /* Keycode or buttons */
    int16_t x;       /* Absolute mouse X */
    int16_t y;       /* Absolute mouse Y */
    uint8_t state;   /* 1 = Pressed, 0 = Released */
} ps2_event_t;
```

---

## 3. Userspace Event Syscall (`SYS_GET_EVENT`)

A dedicated non-blocking system call, `SYS_GET_EVENT` (vector 23), allows userspace to drain events from the kernel queue:
```c
int sys_get_event(ps2_event_t* ev);
```
- Returns `1` if an event was popped and written to `ev`.
- Returns `0` if the ring buffer is empty.
- Performs user memory validation before writing to `ev`.

---

## 4. LVGL Input Integration
In `/bin/desktop64.elf`, `desktop_poll_events()` drains all pending kernel events:
- Mouse packets update LVGL mouse indev coordinates and button state.
- Key events are forwarded to the focused LVGL keypad indev object or text area.

