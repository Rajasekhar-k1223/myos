# ELSEA OS Sprint 5 Phase 5: USB HID Subsystem Architecture

## 1. Overview and Purpose

Human Interface Devices (HID) are peripheral devices designed for direct user interaction, primarily comprising keyboards, mice, pointing devices, game controllers, and touchpads. On modern UEFI platforms (such as the target Intel Core Ultra 7 255H / Arrow Lake-H system), legacy PS/2 controllers (8042) are either emulated via firmware System Management Mode (SMM) or completely omitted in pure UEFI Class 3 implementations. Operating system survivability and interactive desktop usability therefore mandate a native USB HID driver stack running directly on top of the x86-64 xHCI host controller.

ELSEA OS Sprint 5 Phase 5 establishes the native 64-bit USB HID subsystem (`src/arch/x86_64/drivers/usb/hid/` and `src/arch/x86_64/input/`), enabling:
1. **Device Identification**: Discovery and classification of USB HID peripherals under USB Class `0x03`.
2. **Protocol Negotiation**: Seamless support for both USB HID Boot Protocol (Subclass `0x01`, Protocols `0x01` Keyboard and `0x02` Mouse) and generic HID Report Protocol.
3. **Endpoint Configuration**: Hardware Interrupt IN endpoint scheduling via xHCI Configure Endpoint commands.
4. **DMA Streaming**: Continuous transfer ring replenishment for interrupt-driven peripheral report delivery.
5. **Unified Kernel Input**: Decoupled event propagation from hardware drivers into a bounded kernel input queue accessible by userspace desktop environments.

---

## 2. Layered Architecture

```
+-------------------------------------------------------------------------+
|                  Ring 3 Userspace Desktop (desktop64.elf)               |
|            LVGL v8 Window Manager & Terminal (sys_get_event)            |
+-------------------------------------------------------------------------+
                                    ▲
                                    │ Syscall 23 / SYS_GET_EVENT
                                    ▼
+-------------------------------------------------------------------------+
|               Unified Kernel Input Subsystem (input64)                  |
|   256-Entry Bounded Event Queue | Pointer Clamping | Multi-Device Table |
+-------------------------------------------------------------------------+
             ▲                                            ▲
             │                                            │
+----------------------------+               +----------------------------+
|  USB HID Keyboard Driver   |               |    USB HID Mouse Driver    |
|   (keyboard64.h / .c)      |               |     (mouse64.h / .c)       |
| Key Translation | Modifiers|               | Relative X/Y | Wheel | Btn |
+----------------------------+               +----------------------------+
             ▲                                            ▲
             └──────────────────────┬─────────────────────┘
                                    │
+-------------------------------------------------------------------------+
|                  Central HID Manager (hid64.h / .c)                     |
|  Device Attachment | Descriptors | Report Parser | Interrupt IN Rings   |
+-------------------------------------------------------------------------+
                                    ▲
                                    │ Control Transfers & Normal TRBs
                                    ▼
+-------------------------------------------------------------------------+
|                   USB xHCI Host Controller Driver                       |
|   DCBAA | Command Ring | Event Ring | Doorbell Registers | Root Hub     |
+-------------------------------------------------------------------------+
                                    ▲
                                    │ DMA Transfers & MMIO Registers
                                    ▼
+-------------------------------------------------------------------------+
|              Physical PCIe USB Host Controller & Peripherals            |
+-------------------------------------------------------------------------+
```

---

## 3. HID Interface and Protocol Classification

During USB device enumeration, the xHCI driver reads the full Configuration Descriptor hierarchy via control transfers. The HID subsystem inspects all Interface Descriptors (`bDescriptorType == 0x04`):

| USB Class Code | Meaning | Subclass | Protocol | Driver Association |
| :---: | :---: | :---: | :---: | :--- |
| `0x03` | HID | `0x01` (Boot) | `0x01` (Keyboard) | `keyboard64` (Boot Protocol Keyboard) |
| `0x03` | HID | `0x01` (Boot) | `0x02` (Mouse) | `mouse64` (Boot Protocol Mouse) |
| `0x03` | HID | `0x00` (None) | `0x00` (None) | `hid_parser` (Generic Report Protocol) |

### Protocol Negotiation Sequence
1. **`SET_CONFIGURATION` (`bRequest = 0x09`)**: Selects the active configuration value (typically 1).
2. **`SET_PROTOCOL` (`bRequest = 0x0B`)**: Programs `wValue = 0` (Boot Protocol). This forces keyboards to emit standard 8-byte reports and mice to emit standard 3-to-4 byte reports regardless of report descriptor complexity.
3. **`SET_IDLE` (`bRequest = 0x0A`)**: Programs `wValue = 0` (duration = 0, reports only generated when input state changes).
4. **Report Descriptor Acquisition**: Reads `wDescriptorLength` bytes from HID descriptor (`0x21`) and parses Short Items via `hid_parse_report_descriptor()`.

---

## 4. Multi-Device and Hotplug Architecture

The subsystem maintains an array of up to 8 active HID devices (`hid_device_t s_devices[HID_MAX_DEVICES]`):
- Each connected device receives a unique Device Context Index (`DCI`), a dedicated 64-entry Transfer Ring allocated from `dma64`, and an independent DMA report buffer.
- Devices operate completely independently: typing on a USB keyboard does not interfere with USB mouse motion.
- Disconnecting a device deactivates its registration in `input64`, deallocates its DMA buffers, and preserves all other active peripherals without system instability.
