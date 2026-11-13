# ELSEA OS – Sprint 7 Phase 0: I²C & Laptop HID Readiness Report

## 1. Laptop Input Architecture Context

On desktop systems and virtual machines (QEMU), keyboards and mice communicate almost exclusively via:
1. **Legacy PS/2 (i8042)**: Emulated keyboard on IRQ 1, emulated mouse on IRQ 12. Supported in ELSEA OS via `ps2_64.c`.
2. **USB HID**: High-speed keyboards and mice connected via USB xHCI controllers. Supported in ELSEA OS via `xhci64.c` and `hid64.c`.

However, on modern physical laptops (Intel Skylake through 14th Gen, AMD Ryzen), the internal keyboard and multi-touch trackpad are routed through **I²C host controllers** adhering to the Microsoft Precision Touchpad specification (I2C-HID protocol, ACPI `PNP0C50`).

## 2. Technical Stack Audit for I²C & Internal Trackpads

To support internal laptop trackpads without disrupting existing USB and PS/2 devices, an 8-layer subsystem is required:

```
+-----------------------------------------------------------------------+
| Ring 3 Applications & LVGL Window Compositor (Mouse/Keyboard Events)  |
+-----------------------------------------------------------------------+
                                   ^
                                   | input_event_t (X, Y, Buttons)
+-----------------------------------------------------------------------+
| Unified Input Core (input64.c): Mouse Acceleration, Button States     |
+-----------------------------------------------------------------------+
        ^                               ^                       ^
        |                               |                       |
+---------------+             +------------------+     +----------------+
| PS/2 Driver   |             | USB HID Driver   |     | I2C HID Driver |
| (ps2_64.c)    |             | (hid64.c)        |     | (i2c_hid64.c)  |
+---------------+             +------------------+     +----------------+
        |                               |                       |
+---------------+             +------------------+     +----------------+
| i8042 Ports   |             | xHCI USB Driver  |     | HID Report     |
| 0x60 / 0x64   |             | (xhci64.c)       |     | Descriptor     |
+---------------+             +------------------+     | Parser (hid_*) |
                                                        +----------------+
                                                                |
                                                       +----------------+
                                                       | I2C Core & Bus |
                                                       | Controller     |
                                                       | (Intel LPSS /  |
                                                       |  DesignWare)   |
                                                       +----------------+
                                                                |
                                                       +----------------+
                                                       | PCI / ACPI     |
                                                       | MMIO & GPIO    |
                                                       | Interrupts     |
                                                       +----------------+
```

## 3. Subsystem Gap Analysis

| Component | Status | Description & Engineering Gap |
| :--- | :--- | :--- |
| **Unified Input Event Core** | **IMPLEMENTED** | `src/arch/x86_64/input/input64.c` implements `input_event_t` queue, button bitmasks, mouse coordinates, and device registration. `INPUT_DEV_TOUCHPAD` enum exists. |
| **HID Report Descriptor Parser**| **IMPLEMENTED** | `src/arch/x86_64/drivers/usb/hid/hid_parser.c` successfully parses HID items, usages (Generic Desktop, Digitizer/Touchpad), collections, and report IDs. It can be reused directly for I2C HID! |
| **I2C Host Controller Driver** | **MISSING** | No driver exists for the Synopsys DesignWare I²C IP core (used by both Intel LPSS PCH and AMD FCH). Requires register-level MMIO driver for standard/fast mode (100 kHz / 400 kHz) transactions. |
| **I2C-HID Protocol Driver** | **MISSING** | Protocol defined in Microsoft *HID over I2C Protocol Specification v1.00*. Reads 30-byte HID Descriptor via 16-bit register offset, issues reset command, reads input reports. |
| **ACPI Device Discovery (`_CRS`)**| **MISSING** | On laptops, I²C touchpads are declared in ACPI DSDT (e.g. `SYNA2B31`, `ELAN0501`). The kernel must parse `_CRS` (Current Resource Settings) to extract the I²C slave address and GPIO interrupt pin. |
| **GPIO / Pinctrl Driver** | **MISSING** | Trackpad interrupts are rarely wired to standard IOAPIC GSIs; they are routed through the Intel/AMD GPIO controller (e.g. Intel Sunrisepoint/Cannonlake/Tigerlake PCH GPIO). An Intel/AMD GPIO interrupt router is required to service touch events. |

## 4. Architectural Protection of Existing Input Devices

A critical requirement is that adding I²C HID support must never destabilize existing USB or PS/2 devices:
1. **Unified Event Aggregator**: `input64.c` already operates as a centralized consumer-agnostic event bus. Both `keyboard64.c` and `mouse64.c` emit generic `input_event_t` packets.
2. **Device Independence**: PS/2, USB HID, and future I²C HID devices register independently with distinct `device_id` values. An error or timeout in an I²C bus transaction has zero effect on the USB xHCI event ring or PS/2 port interrupts.
3. **Graceful Fallback**: If an I²C host controller or touchpad is absent (as in desktop PCs or default QEMU), the I²C driver logs non-presence and terminates cleanly without claiming memory or interrupt lines.

## 5. Feasibility Verdict

- **Readiness Status**: **`BLOCKED PENDING I2C / GPIO DRIVERS`**
- **Reusability**: 100% of the HID report descriptor parser (`hid_parser.c`) and the unified input subsystem (`input64.c`) can be shared with I2C HID.
- **Complexity**: High (requires DesignWare I²C MMIO driver + Intel/AMD PCH GPIO interrupt controller driver + ACPI `_CRS` descriptor parser).
