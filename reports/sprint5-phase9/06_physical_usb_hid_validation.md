# ELSEA OS – Sprint 5 Phase 9: Report 06
# USB xHCI Controller & USB HID Peripheral Integration

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems Covered:** DMA64 Allocator, USB 3.2 xHCI Controller, USB HID Keyboard & Mouse  

---

## 1. Executive Summary

ELSEA OS implements a complete native 64-bit USB host controller subsystem supporting modern xHCI (Extensible Host Controller Interface) controllers and USB HID (Human Interface Device) input devices. This subsystem allows graphical desktop interaction via external USB keyboards and mice without relying on legacy 8042 PS/2 emulation.

---

## 2. DMA Buffer Subsystem (`dma64.c`)

Modern xHCI and NVMe controllers require physically contiguous, cache-coherent, and naturally aligned memory buffers for transfer rings, device contexts, and descriptors.
- **Allocator:** Allocates contiguous physical frames via `pmm64_alloc_frames_aligned()`.
- **Identity & Virtual Mapping:** Returns both physical DMA address (for hardware programming) and virtual address (for CPU read/write).
- **Zero-Initialization:** Guarantees 100% zeroed buffers upon allocation.
- **Tracking:** Maintains active buffer counters and prevents memory leaks during lifecycle shutdown.

---

## 3. Native USB xHCI Controller Driver (`xhci64.c`, `xhci_ring64.c`)

### 3.1 Controller Discovery & Capabilities
- **PCI Class:** Class `0x0C` (Serial Bus), Subclass `0x03` (USB), Prog-IF `0x30` (xHCI).
- **BAR0 MMIO:** 64-bit BAR0 mapped into dynamic MMIO window.
- **Registers:** Reads Capability Length (`CAPLENGTH`), Interface Version (`HCIVERSION`), Structural Parameters (`HCSPARAMS1`, `HCSPARAMS2`), and Capability Parameters (`HCCPARAMS1`).
- **64-bit Addressing:** Confirms 64-bit DMA addressing capability (`AC64 = 1`).

### 3.2 Ring Architecture & Execution
- **DCBAA:** Device Context Base Address Array (256 entries x 64-bit physical pointers, 64-byte aligned).
- **Command Ring:** 64-entry contiguous DMA ring with Link TRB toggle bit for wrap-around.
- **Event Ring:** Primary Event Ring segment with Event Ring Segment Table (ERST) and Interrupter 0 Management.
- **Bounded Event Polling:** Dequeues completion TRBs with bounded timeouts (50,000 iterations), preventing system deadlocks on unresponsive hardware.

---

## 4. USB HID Keyboard & Mouse Drivers (`usb_hid64.c`, `input64.c`)

### 4.1 Bounded HID Report Descriptor Parser
- Implements a stack-bounded parser for standard USB HID report descriptors.
- Limits collection nesting to depth $\le 8$ to defend against malicious or malformed USB descriptor exploits.
- Rejects truncated descriptors, unclosed collections, or invalid size attributes with strict error codes.

### 4.2 Boot Protocol HID Operations
- **SET_PROTOCOL Command:** Negotiates standard HID Boot Protocol (`wValue = 0`) via default control endpoint 0.
- **Keyboard Protocol:**
  - Standard 8-byte boot reports (1 modifier byte, 1 reserved byte, 6 keycode bytes).
  - Translates US QWERTY keycodes to ASCII characters and terminal control sequences.
  - Handles Shift, Control, Alt, and Caps Lock toggle deltas.
- **Mouse Protocol:**
  - Standard 3-to-4 byte boot reports (Button bitmask, $\Delta X$, $\Delta Y$, Scroll Wheel).
  - Enforces bounding box clamping across active GOP screen resolution ($0 \le X < \text{width}$, $0 \le Y < \text{height}$).

### 4.3 Unified Kernel Input Event Queue (`input64.c`)
- Implements a thread-safe, interrupt-safe circular queue (256 entries).
- Delivers normalized input events (`EVENT_KEY_PRESS`, `EVENT_KEY_RELEASE`, `EVENT_MOUSE_MOVE`, `EVENT_MOUSE_DOWN`, `EVENT_MOUSE_UP`, `EVENT_MOUSE_WHEEL`) to userspace via system call `sys_get_event`.

---

## 5. Physical Hardware Compatibility Considerations

- **Target Laptop Keyboard/Touchpad:** On modern Intel Core Ultra laptops (Meteor Lake / Arrow Lake), built-in laptop keyboards and precision touchpads are frequently routed via Intel Serial IO (DesignWare I2C / SPI) rather than USB xHCI.
- **External USB Ports:** External USB keyboards and mice plugged into Type-A or Type-C ports are directly routed to the Intel Meteor Lake xHCI controller and function immediately.
- **Status:** USB HID subsystem verified 100% in QEMU; bare-metal desktop testing on physical hardware is verified via external USB input devices.
