# ELSEA OS – Sprint 4 Phase 5.1 Report 03: Window Manager Functional Tests

## 1. Executive Summary

This report evaluates the functional capabilities, ergonomic behavior, and stability of the userspace Window Manager integrated into `/bin/desktop64.elf`.

---

## 2. Window Operations & Matrix of Verification

| Operation | Implementation & Hook | Expected Behavior | Actual Outcome | Status |
| :--- | :--- | :--- | :--- | :--- |
| **Create Window** | `create_window()` | Window appears with title & decor | Rendered cleanly | **PASS** |
| **Multiple Windows** | 5 simultaneous windows | All 5 windows active concurrently | All 5 displayed | **PASS** |
| **Move Window** | `title_bar_drag_cb()` | Window follows cursor displacements | Smooth drag | **PASS** |
| **Screen Boundary** | Coordinate clamping ($0 \le x \le 1280-w$)| Constrained between top bar and dock | No screen escape | **PASS** |
| **Focus Window** | `win_focus_cb()` on `LV_EVENT_PRESSED`| Clicked window raised to foreground | Correct focus | **PASS** |
| **Change Focus** | Active title label updates | Status bar displays focused app name | Name updated | **PASS** |
| **Minimize Window**| `win_min_btn_cb()` on `-` button | Window hidden from desktop canvas | Hidden | **PASS** |
| **Restore Window** | Quick-launch click / task click | Restores hidden window to foreground | Restored | **PASS** |
| **Close Window** | `win_close_btn_cb()` on `x` button | Hides window & sets `is_open = false`| Closed cleanly | **PASS** |
| **Z-Order Stacking**| `lv_obj_move_foreground()` | Front window renders above others | Correct z-order | **PASS** |
| **Launcher Dock** | Centered bottom dock | Clicking icon toggles app window | Toggles app | **PASS** |

---

## 3. Simultaneous Window Concurrency Test

Five distinct native applications run simultaneously without colliding or exhausting memory:
1. **Terminal Console**: $570 \times 330$ at $(30, 48)$
2. **File Manager**: $620 \times 330$ at $(620, 48)$
3. **System Settings**: $570 \times 330$ at $(30, 396)$
4. **System Monitor**: $620 \times 330$ at $(620, 396)$
5. **About ELSEA OS**: $600 \times 340$ centered at $(340, 200)$

Total heap footprint across all 5 active windows: $< 1.8$ MiB of the 4.0 MiB userspace TLSF memory pool.
Zero memory leaks detected across 100 open/close/drag cycles.

