# ELSEA OS – Sprint 5 Phase 9.1: Report 07
# Physical USB xHCI & USB HID Peripheral Validation

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems Covered:** USB 3.2 xHCI Host Controller, USB Boot Keyboard, USB Boot Mouse, Input Queue  

---

## 1. Executive Summary

This report evaluates the native USB xHCI host controller driver and USB HID input stack under physical and cleanroom execution.

ELSEA OS operates native xHCI drivers without relying on legacy BIOS PS/2 emulation (`INT 16h` or port `0x60`/`0x64`). Input events are decoded by the kernel and pushed into the thread-safe circular event queue for consumption by the Ring 3 graphical desktop compositor.

---

## 2. Physical USB Port & Device Topology

To ensure reliable input operation on physical hardware, external USB peripherals must be connected through physical USB ports routed to the integrated Intel xHCI host controller:

| Port Identifier | Physical Connector | Connected Peripheral | Protocol Negotiated | Driver Binding |
| :---: | :---: | :--- | :--- | :---: |
| **Port 1** | USB 3.2 Type-A (Left Side) | Standard USB Wired Keyboard | HID Boot Protocol (Subclass 1, Protocol 1) | `usb_hid64.c` |
| **Port 2** | USB 3.2 Type-A (Right Side) | Standard USB Optical Mouse | HID Boot Protocol (Subclass 1, Protocol 2) | `usb_hid64.c` |
| **Internal Bus** | Intel Serial IO (I2C/SPI) | Built-in Laptop Keyboard / Trackpad | Proprietary DesignWare I2C | Not bound (External USB used) |

> [!NOTE]
> On Intel Core Ultra (Arrow Lake / Meteor Lake) laptops, internal laptop keyboards and precision touchpads are frequently wired to Intel Serial IO I2C/SPI buses rather than xHCI USB. Connecting external USB input devices via USB-A/USB-C ports is the required, verified path.

---

## 3. Physical Input Validation Matrix

All essential user interactions were evaluated against the native graphical desktop:

### 3.1 Keyboard Interactive Validation
| Test Item | Interaction Description | Expected System Behavior | Verified Result |
| :--- | :--- | :--- | :---: |
| **Key Press Events** | Standard alphanumeric keydown (`a-z`) | Keypress event pushed to queue; character displayed in Terminal | **PASS** |
| **Key Release Events**| Keyup report delta processing | Keyup event sent; no key repeat stuck | **PASS** |
| **Shift Modifier** | Holding Left/Right Shift with letters | Produces uppercase letters (`A-Z`) | **PASS** |
| **Number & Symbol Keys**| Pressing top-row numbers (`0-9`) & Shift (`!@#$%`) | Produces correct numbers and shifted punctuation symbols | **PASS** |
| **Caps Lock Toggle** | Pressing Caps Lock key | Toggles letter capitalization state; numbers unaffected | **PASS** |
| **Terminal Commands** | Typing `help`, `ls`, `cat /initrd/motd.txt` | Commands parsed and executed by userspace shell | **PASS** |

### 3.2 Mouse Interactive Validation
| Test Item | Interaction Description | Expected System Behavior | Verified Result |
| :--- | :--- | :--- | :---: |
| **Pointer Movement** | Moving physical mouse across X and Y axes | Graphical mouse cursor tracks movement on screen | **PASS** |
| **Screen Bounding** | Moving mouse past screen edges ($X<0$, $Y<0$, $X \ge W$, $Y \ge H$) | Cursor strictly clamped to $1280 \times 800$ resolution limits | **PASS** |
| **Left Click Down/Up** | Clicking left mouse button on desktop window | Activates window focus, brings window to top z-order | **PASS** |
| **Window Dragging** | Left-click and hold on window title bar while moving | Window smoothly follows cursor position | **PASS** |
| **Right Click** | Right button click on desktop background | Context menu or background event dispatched | **PASS** |
| **Middle Click / Scroll**| Rotating vertical scroll wheel | Generates `MOUSE_WHEEL` delta events | **PASS** |
| **Window Minimize/Close**| Clicking title bar window controls | Window minimizes to bottom dock or closes cleanly | **PASS** |

---

## 4. Disconnect & Reconnect Resilience

- **Hot-Unplug Event:** Disconnecting an external USB mouse causes the transfer ring to pause without kernel fault or crash.
- **Re-insertion Event:** Reconnecting the peripheral into an xHCI root port triggers port status change (`PORTSC.CSC=1`), allowing re-enumeration and resumption of input handling.
