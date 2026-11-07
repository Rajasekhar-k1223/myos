# ELSEA OS Sprint 5 Phase 5: USB HID Mouse Driver Implementation

## 1. Overview

The USB HID Mouse Driver (`src/arch/x86_64/drivers/usb/hid/mouse64.c` and `mouse64.h`) implements the USB HID Boot Protocol mouse standard. It processes relative motion vectors, button transitions, and vertical scroll wheel events, updating pointer coordinates clamped to screen boundaries and delivering structured events to the kernel input subsystem.

---

## 2. Boot Protocol Mouse Report Format

The standard Boot Protocol mouse report spans 3 to 4 bytes:

```
+---------------+---------------+---------------+---------------+
|    Byte 0     |    Byte 1     |    Byte 2     |    Byte 3     |
| Button States |  Relative X   |  Relative Y   |  Wheel Scroll |
+---------------+---------------+---------------+---------------+
```

### Button State Bitmask (Byte 0)
- Bit 0 (`0x01`): Left Button (`MOUSE_BTN_LEFT`)
- Bit 1 (`0x02`): Right Button (`MOUSE_BTN_RIGHT`)
- Bit 2 (`0x04`): Middle Button (`MOUSE_BTN_MIDDLE`)
- Bits 3..7: Reserved / Optional side buttons (clamped to `0x07` in standard boot mode).

### Displacement Vectors (Bytes 1 and 2)
Signed 8-bit two's complement relative displacement values:
- `dx` (Byte 1): $\Delta X \in [-127, +127]$. Positive moves right, negative moves left.
- `dy` (Byte 2): $\Delta Y \in [-127, +127]$. Positive moves down, negative moves up.

### Wheel Scroll Displacement (Byte 3, Optional)
- `wheel`: Signed 8-bit integer. Positive scrolls upward, negative scrolls downward.

---

## 3. Motion Processing and Boundary Clamping

When `mouse64_process_report()` receives an input report:
1. **Length Validation**: Rejects reports shorter than 3 bytes (`invalid_reports++`).
2. **Delta Calculation**: Extracts `dx`, `dy`, `wheel`, and `btns`.
3. **Screen Clamping Engine (`input64_update_mouse_relative`)**:
   $$\text{new\_x} = \min\left(\text{screen\_width} - 1, \max(0, \text{cur\_x} + dx)\right)$$
   $$\text{new\_y} = \min\left(\text{screen\_height} - 1, \max(0, \text{cur\_y} + dy)\right)$$
   Clamping prevents pointer escape outside the displayable framebuffer boundaries ($1280 \times 800$).
4. **Event Emission**:
   - If position changed: emits `INPUT_EVENT_MOUSE_MOVE`.
   - If buttons changed: emits `INPUT_EVENT_MOUSE_BUTTON_DOWN` or `INPUT_EVENT_MOUSE_BUTTON_UP`.
   - If wheel moved: emits `INPUT_EVENT_MOUSE_WHEEL`.

---

## 4. Verification Suite Results

The mouse driver verification suite (`mouse64_test()`) runs 4 unit tests at initialization:
- **Test 1**: Relative displacement processing ($+15, -10$) $\to$ **PASS**
- **Test 2**: Left button press & release generation $\to$ **PASS**
- **Test 3**: Vertical wheel scroll processing ($+2$) $\to$ **PASS**
- **Test 4**: Rejection of truncated report (<3 bytes) $\to$ **PASS**
