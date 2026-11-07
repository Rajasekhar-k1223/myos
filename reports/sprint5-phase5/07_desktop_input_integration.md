# ELSEA OS Sprint 5 Phase 5: Desktop Input Integration

## 1. Overview

The ELSEA OS graphical desktop environment (`src/user64/gui/desktop64.c`) runs as an unprivileged Ring 3 process (PID 3) built on top of LVGL v8.3.11.

In Sprint 5 Phase 5, the desktop input drivers (`src/user64/gui/lvgl_port/lvgl_driver.c`) receive input events delivered from the kernel's unified input subsystem via `sys_get_event()`.

---

## 2. Event Pumping & LVGL Device Drivers

The desktop event pump executes in userspace at each rendering loop iteration (`lvgl_driver_pump_events()`):

```c
void lvgl_driver_pump_events(void) {
    input_event_t ev;
    while (sys_get_event(&ev) == 1) {
        if (ev.type == EVENT_TYPE_MOUSE_MOVE || ev.type == EVENT_TYPE_MOUSE_BUTTON) {
            s_mouse_x = ev.param1;
            s_mouse_y = ev.param2;
            s_mouse_btn = (uint8_t)ev.code;
        } else if (ev.type == EVENT_TYPE_KEY_DOWN) {
            s_key_pressed = true;
            s_last_key = (uint32_t)ev.param1;
        } else if (ev.type == EVENT_TYPE_KEY_UP) {
            s_key_pressed = false;
        }
    }
}
```

### LVGL Input Drivers:
1. **Pointer Device (`LV_INDEV_TYPE_POINTER`)**:
   - `read_cb` returns `s_mouse_x`, `s_mouse_y`, and `state` (`LV_INDEV_STATE_PR` if left button is down).
   - Governs cursor positioning, window dragging by titlebar, button clicks, close/minimize controls, and menu activation.
2. **Keypad Device (`LV_INDEV_TYPE_KEYPAD`)**:
   - `read_cb` returns `s_last_key` and `state`.
   - Directly feeds focused widgets, such as the Terminal window's command line textarea (`s_term_input`).

---

## 3. Desktop Interaction Capabilities Verified

The following interactive capabilities are active under USB input devices:

- **Terminal Shell Typing**: Keystrokes typed on a physical or virtual USB keyboard appear in the terminal prompt textarea (`s_term_input`), allowing shell command execution on `Enter`.
- **Window Dragging**: Left-clicking a window's titlebar and moving the mouse moves the window smoothly across the screen within bounded desktop coordinates.
- **Window Focus Management**: Clicking any window raises its z-order and transfers active keyboard focus to its inner controls.
- **Titlebar Controls**: Clicking the minimize, maximize, or close buttons triggers window management callbacks.
- **Menu and Button Interaction**: Desktop taskbar launcher, application menus, and buttons respond to USB mouse clicks.
