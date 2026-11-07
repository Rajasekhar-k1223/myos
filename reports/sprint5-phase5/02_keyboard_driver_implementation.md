# ELSEA OS Sprint 5 Phase 5: USB HID Keyboard Driver Implementation

## 1. Overview

The USB HID Keyboard Driver (`src/arch/x86_64/drivers/usb/hid/keyboard64.c` and `keyboard64.h`) implements the USB HID Boot Protocol keyboard specification. It decodes standard 8-byte input reports, tracks key transitions, handles modifier state changes, toggles Caps Lock, translates physical HID usage scancodes into ASCII characters and system keycodes, and feeds discrete press and release events into the kernel input subsystem.

---

## 2. Boot Protocol Keyboard Report Structure

The standard Boot Protocol keyboard report consists of exactly 8 bytes:

```
+------------+------------+------------+------------+------------+------------+------------+------------+
|   Byte 0   |   Byte 1   |   Byte 2   |   Byte 3   |   Byte 4   |   Byte 5   |   Byte 6   |   Byte 7   |
| Modifiers  |  Reserved  | Keycode 1  | Keycode 2  | Keycode 3  | Keycode 4  | Keycode 5  | Keycode 6  |
+------------+------------+------------+------------+------------+------------+------------+------------+
```

### Modifier Bitmask (Byte 0)
- Bit 0 (`0x01`): Left Control (`INPUT_MOD_LCTRL`)
- Bit 1 (`0x02`): Left Shift (`INPUT_MOD_LSHIFT`)
- Bit 2 (`0x04`): Left Alt (`INPUT_MOD_LALT`)
- Bit 3 (`0x08`): Left GUI / Windows (`INPUT_MOD_LGUI`)
- Bit 4 (`0x10`): Right Control (`INPUT_MOD_RCTRL`)
- Bit 5 (`0x20`): Right Shift (`INPUT_MOD_RSHIFT`)
- Bit 6 (`0x40`): Right Alt (`INPUT_MOD_RALT`)
- Bit 7 (`0x80`): Right GUI (`INPUT_MOD_RGUI`)

### Keycode Array (Bytes 2 through 7)
Contains up to 6 simultaneous non-modifier HID usage codes (USB HID Usage Table for Keyboard/Keypad Page `0x07`).
- `0x00`: No key pressed.
- `0x01`: ErrorRollOver (phantom state / buffer overflow).
- `0x04 .. 0x1D`: Letters `'a'` through `'z'`.
- `0x1E .. 0x27`: Numbers `'1'` through `'9'`, and `'0'`.
- `0x28`: Return / Enter (`'\n'`).
- `0x29`: Escape (`0x1B`).
- `0x2A`: Backspace (`'\b'`).
- `0x2B`: Tab (`'\t'`).
- `0x2C`: Spacebar (`' '`).
- `0x39`: Caps Lock.
- `0x4F .. 0x52`: Navigation arrows (Right, Left, Down, Up).

---

## 3. Report Delta Processing Algorithm

To convert raw state reports into discrete `KEY_DOWN` and `KEY_UP` events, the driver maintains `s_prev_keys[6]` and `s_prev_mods`:

1. **Validation**: Check `len >= 8`. If shorter, increment `invalid_reports` and abort.
2. **ErrorRollOver Check**: If `report[2] == 0x01`, ignore the report to prevent processing phantom key artifacts.
3. **Caps Lock State Machine**: If `0x39` (Caps Lock) appears in the current keys array but was NOT present in `s_prev_keys`, invert `caps_lock = !caps_lock`.
4. **Key Release Detection**: For each key $K \in \text{s\_prev\_keys}$:
   If $K \neq 0$ and $K \notin \text{curr\_keys}$:
   - Translate $K$ to ASCII/keycode.
   - Dispatch `input64_push_key(dev_id, false, K, ascii, active_modifiers)`.
   - Increment `key_release_events`.
5. **Key Press Detection**: For each key $K \in \text{curr\_keys}$:
   If $K \neq 0$ and $K \notin \text{s\_prev\_keys}$:
   - Translate $K$ to ASCII/keycode with Shift and Caps Lock rules applied.
   - Dispatch `input64_push_key(dev_id, true, K, ascii, active_modifiers)`.
   - Increment `key_press_events`.
6. **State Update**: Overwrite `s_prev_keys` with `curr_keys` and `s_prev_mods` with `curr_mods`.

---

## 4. Key Translation and Layout Abstraction

The driver implements a modular key translation function (`kbd64_translate_scancode`):

```c
char kbd64_translate_scancode(uint8_t hid_code, bool shift, bool caps);
```

### Capitalization Logic:
For letters `0x04` to `0x1D`:
$$\text{uppercase} = \text{shift} \oplus \text{caps}$$
- When Shift is pressed without Caps Lock: **Uppercase**.
- When Caps Lock is active without Shift: **Uppercase**.
- When Shift is pressed *while* Caps Lock is active: **Lowercase** (inverted).

### Numeric & Punctuation Logic:
- Numbers and punctuation symbols are unaffected by Caps Lock.
- When Shift is active:
  - `'1'` $\to$ `'!'`
  - `'2'` $\to$ `'@'`
  - `'/'` $\to$ `'?'`
  - `'-'` $\to$ `'_'`
  - `'='` $\to$ `'+'`
  - `'['` $\to$ `'{'`
  - `']'` $\to$ `'}'`

The table-driven structure separates physical HID scancodes from ASCII values, paving the way for future international layout mappings (such as UK, German QWERTZ, or French AZERTY).

---

## 5. Verification Suite Results

The self-test suite (`kbd64_test()`) runs 5 verification tests at boot:
- **Test 1**: Unshifted US keycode translation (`'a'`, `'1'`, `'\n'`) $\to$ **PASS**
- **Test 2**: Shifted US keycode translation (`'A'`, `'!'`, `'?'`) $\to$ **PASS**
- **Test 3**: Caps Lock translation logic $\to$ **PASS**
- **Test 4**: Report delta processing (1 press, 1 release) $\to$ **PASS**
- **Test 5**: Safe rejection of truncated reports (<8 bytes) $\to$ **PASS**
