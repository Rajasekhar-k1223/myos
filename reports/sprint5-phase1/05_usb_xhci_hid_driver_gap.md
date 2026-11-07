# ELSEA OS – Sprint 5 Phase 1: Report 05
# USB xHCI & HID Driver Gap Audit

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Subsystems:** Extensible Host Controller Interface (xHCI 1.1/1.2), USB Core, USB Human Interface Device (HID)  
**Priority Rank:** **Priority 1 (xHCI)** & **Priority 2 (HID)**  
**Target Hardware:** Intel Core Ultra 7 255H Integrated xHCI Controller  

---

## 1. Context & Necessity

On the Intel Core Ultra 7 255H mobile platform, all user input devices—both internal laptop keyboard/touchpad and external USB peripherals—are wired to USB host controllers or I2C serial busses. Legacy Intel 8042 PS/2 controller chips are omitted from the motherboard bill-of-materials.
Without native xHCI and USB HID drivers in the 64-bit kernel:
- The LVGL v8 graphical desktop boots and displays properly on the screen.
- However, the system is completely unresponsive to physical keystrokes or mouse cursor movements.

---

## 2. Existing 32-Bit xHCI Implementation vs 64-Bit Requirements

The repository contains an initial 32-bit driver in `src/xhci.c`. The following gap analysis details the work required to transition to a production native 64-bit driver:

| Component | 32-Bit Implementation (`src/xhci.c`) | Native 64-Bit Requirement (`xhci64.c`) | Status / Gap |
| :--- | :--- | :--- | :--- |
| **PCI Discovery** | Scans class `0x0C0330` with `pci_read_config_32` | Uses `pci64` to discover controller & 64-bit BAR0 | **Porting Required** |
| **MMIO Mapping** | Direct physical pointer cast `(volatile uint32_t*)bar0` | Dynamic MMIO mapping via `vmm64_map_mmio` | **Gap: VMM mapping** |
| **Controller Reset** | Stops controller (`Run/Stop=0`), issues HCRST | Same protocol with microsecond timeout calibration | **Reusable logic** |
| **Command Ring** | 64 TRBs, link TRB toggle | 64-bit DMA ring allocated from `pmm64` | **Expand for 64-bit ptrs** |
| **Event Ring (ERST)**| 64 TRBs + 1-entry ERST segment table | 64-bit ERSTBA, ERDP update with EHB bit | **Expand for 64-bit ptrs** |
| **No-Op Command** | Posts No-Op TRB, rings Doorbell 0 | Used for controller liveness verification | **Functional** |
| **Device Slot Context**| **NONE** | Must allocate DCBAA (Device Context Base Address Array) | **MISSING** |
| **Enable Slot Command**| **NONE** | Issues TRB `ENABLE_SLOT` to acquire Slot ID | **MISSING** |
| **Address Device** | **NONE** | Issues TRB `ADDRESS_DEVICE` with Input Context | **MISSING** |
| **Endpoint 0 (EP0)** | **NONE** | Allocates transfer ring for control transfers | **MISSING** |
| **Interrupt Endpoints**| **NONE** | Allocates transfer ring for HID periodic reports | **MISSING** |

---

## 3. xHCI Data Structures Architecture

```mermaid
classDiagram
    class XHCI_Controller {
        +uint64_t mmio_base
        +uint32_t max_slots
        +uint32_t max_ports
        +uint64_t dcbaa_phys
        +cmd_ring_t cmd_ring
        +evt_ring_t evt_ring
    }
    class DCBAA {
        +uint64_t slot_context_ptr[256]
    }
    class DeviceContext {
        +slot_context_t slot
        +endpoint_context_t ep0
        +endpoint_context_t ep_in[15]
        +endpoint_context_t ep_out[15]
    }
    class TransferRing {
        +trb_t trbs[64]
        +uint32_t enqueue_idx
        +uint32_t dequeue_idx
        +uint8_t cycle_state
    }
    XHCI_Controller --> DCBAA : Points to
    DCBAA --> DeviceContext : Slot ID Index
    DeviceContext --> TransferRing : Endpoint TR Dequeue Pointer
```

---

## 4. USB HID Boot Protocol Implementation Architecture

To ensure zero-dependency, rapid keyboard and mouse operation without requiring a full USB HID Report Descriptor parser (which spans thousands of lines of complex specification):
ELSEA OS will implement the standardized **USB HID Boot Protocol** (USB HID Spec Appendix B):

### 4.1 USB Boot Protocol Keyboard
- **Interface Protocol:** Subclass `0x01` (Boot Interface), Protocol `0x01` (Keyboard).
- **Control Request:** `SET_PROTOCOL(0)` switches device from complex report mode to 8-byte fixed boot report mode.
- **Boot Report Structure (8 bytes):**
  - `Byte 0`: Modifier keys bitmask (Ctrl, Shift, Alt, GUI).
  - `Byte 1`: Reserved (`0x00`).
  - `Bytes 2..7`: Keycode array (up to 6 simultaneous pressed keys in USB HID usage tables).
- **Integration:** Keycodes translated directly to ASCII / ScanCode and dispatched into the existing `ps2_64_push_event()` queue consumed by userspace `desktop64.elf`.

### 4.2 USB Boot Protocol Mouse
- **Interface Protocol:** Subclass `0x01` (Boot Interface), Protocol `0x02` (Mouse).
- **Control Request:** `SET_PROTOCOL(0)` switches device to fixed 3-byte boot report mode.
- **Boot Report Structure (3 bytes):**
  - `Byte 0`: Button bitmask (Bit 0: Left, Bit 1: Right, Bit 2: Middle).
  - `Byte 1`: Relative X displacement (signed 8-bit integer, $-128..+127$).
  - `Byte 2`: Relative Y displacement (signed 8-bit integer, $-128..+127$).
- **Integration:** Clamped to active screen resolution ($1280 \times 800$, $1920 \times 1080$) and dispatched as `ELSE_INPUT_EVENT_MOUSE_MOVE` and `ELSE_INPUT_EVENT_MOUSE_BUTTON` events.

---

## 5. Safe Implementation Sequence

1. **Step 1:** Implement `pci64` discovery and locate controller `0x0C0330`.
2. **Step 2:** Map 64-bit BAR0 via `vmm64_map_mmio()`.
3. **Step 3:** Perform controller reset and configure Command/Event Rings using 64-bit physical addresses.
4. **Step 4:** Verify controller responsiveness by posting No-Op commands and reading port connect status (`PORTSC`).
5. **Step 5:** Allocate DCBAA and implement `ENABLE_SLOT` and `ADDRESS_DEVICE`.
6. **Step 6:** Query Device & Interface Descriptors; detect Boot Keyboard (`0x0101`) and Boot Mouse (`0x0102`).
7. **Step 7:** Spawn polling worker or hook periodic timer interrupt to transfer HID reports to desktop event loop.
