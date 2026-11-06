# ELSEA OS – Sprint 4 Phase 5 Report 06: Window Manager Implementation

## 1. Executive Summary

This report covers the design, capabilities, and lifecycle management of the native window manager within `/bin/desktop64.elf`.

---

## 2. Window Features & Management

The window manager provides standard modern desktop window ergonomics:
1. **Title Bar**:
   - Displays the application name and icon.
   - Contains a standard Close button (`X`), which triggers a clean window destruction callback and frees widget resources.
2. **Interactive Dragging & Movement**:
   - Clicking and dragging the title bar recalculates the window position $(x, y)$ relative to the screen bounds.
   - Constrained to the screen boundaries: windows cannot be dragged past the screen edges or under the top taskbar ($y \ge 32$).
3. **Z-Ordering & Focus**:
   - Clicking anywhere within an application window moves its object to the foreground using `lv_obj_move_foreground(win)`.
   - The active window receives focused keyboard input styling and event priority.
4. **Window Resizing & Layout**:
   - Windows default to ergonomic sizes (e.g., Terminal $600 \times 400$, File Manager $640 \times 420$, Settings $500 \times 360$, System Monitor $520 \times 380$).
   - Content areas inside each window use standard LVGL flex or grid layouts with custom styling (dark slate background `#1e1e2e`, cyan accent `#89b4fa`).

---

## 3. Window Destruction and Resource Cleanup

When an application window is closed:
```c
static void win_close_cb(lv_event_t* e) {
    lv_obj_t* win = lv_event_get_user_data(e);
    if (win) {
        lv_obj_del(win);
    }
}
```
All child widgets (labels, buttons, text areas, lists) are automatically recursively reclaimed within the 4 MiB internal heap, preventing resource leaks.

