# ELSEA OS Sprint 5 Phase 4: USB Device Enumeration

## 1. Enumeration Protocol Pipeline

The xHCI USB device enumeration protocol is structurally distinct from legacy UHCI/OHCI/EHCI architectures. In xHCI, the host controller manages hardware device slots, virtual endpoint contexts, and transaction scheduling:

```
[ Root Port Connected & Reset Complete ]
                   │
                   ▼
       1. Issue 'Enable Slot' TRB
                   │
                   ├─► Event Ring: Command Completion Event TRB
                   │   Extract: Assigned Slot ID (e.g. Slot 1)
                   ▼
 2. Allocate & Initialize Contexts & Transfer Ring
    - Input Control Context (Add Flags: Slot & EP0)
    - Slot Context (Route String, Speed, Root Port Num, Context Entries = 1)
    - Endpoint 0 Context (EP Type = Control, MaxPacketSize, TR Dequeue Ptr, DCS = 1)
    - EP0 Transfer Ring (64 TRBs + Link TRB)
    - Register Output Context in DCBAA[Slot ID]
                   │
                   ▼
     3. Issue 'Address Device' TRB
                   │
                   ├─► Event Ring: Command Completion Event TRB
                   │   xHCI issues SET_ADDRESS USB packet to physical device
                   ▼
     4. Submit Control Transfer on EP0
        - Setup Stage TRB (GET_DESCRIPTOR: Device, 18 bytes)
        - Data Stage TRB (Pointer to DMA data buffer)
        - Status Stage TRB (Direction: In, IOC = 1)
        - Ring Slot Doorbell (Target = Endpoint 1 / EP0)
                   │
                   ├─► Event Ring: Transfer Event TRB
                   │   Verify: Completion Code = SUCCESS (1)
                   ▼
     5. Parse USB Standard Device Descriptor
        - bLength (18) & bDescriptorType (0x01)
        - bcdUSB (e.g., 0x0200)
        - bDeviceClass, bDeviceSubClass, bDeviceProtocol
        - bMaxPacketSize0
        - idVendor & idProduct
        - bNumConfigurations
```

---

## 2. Command Execution: Enable Slot

When a connected port is reset, the OS kernel issues an **Enable Slot Command**:
- `xhci_trb_t trb`: `control = (TRB_TYPE_ENABLE_SLOT << 10) | cycle_state`.
- Enqueued on Command Ring; Doorbell 0 is rung.
- The controller assigns the lowest free slot index (e.g. `1` for the first device, `2` for the second) and emits a Command Completion Event.
- The returned slot ID is extracted from bits 31:24 of `event.control`.

---

## 3. Context Structures and DMA Allocation

For each active slot, the following data structures are allocated via `dma64_alloc`:
1. **Input Control Context**:
   - `drop_flags = 0`
   - `add_flags = (1 << 0) | (1 << 1)` (Enables Slot Context and Endpoint 0 Context).
2. **Input Slot Context**:
   - `field[0]`: `(speed << 20) | (1 << 27)` (Number of active context entries = 1).
   - `field[1]`: `(port_num << 16)` (Root Hub Port Number routing).
3. **Input Endpoint 0 Context**:
   - `field[1]`: `(EP_TYPE_CONTROL << 3) | (max_packet_size << 16) | (3 << 1)` (Error count = 3, Control Bi-directional).
   - `field[2]`: Lower 32 bits of EP0 Transfer Ring Physical Address $\mid 1$ (`DCS = 1`, Dequeue Cycle State).
   - `field[3]`: Upper 32 bits of EP0 Transfer Ring Physical Address.
   - `field[4]`: Average TRB length (8 bytes).
4. **Output Device Context**:
   - Allocated as a zeroed 4096-byte DMA frame.
   - Physical address registered directly into `DCBAA[slot_id]`.
5. **Endpoint 0 Transfer Ring**:
   - 64 TRBs allocated via `dma64_alloc`.
   - Entry 63 configured as a Link TRB with `Toggle Cycle = 1`, pointing to Entry 0.

---

## 4. Address Device Command

The kernel issues the **Address Device Command**:
- `trb.parameter`: Physical address of the Input Control Context.
- `trb.control`: `(TRB_TYPE_ADDRESS_DEVICE << 10) | (slot_id << 24) | cycle_state`.
- When the controller processes this command, it updates the internal slot state, configures hardware endpoint scheduling, transmits the standard `SET_ADDRESS` control request over USB, and sets the device into the Addressed state.
- Completion is verified via Command Completion Event TRB (`Completion Code = 1, SUCCESS`).

---

## 5. Control Transfer: GET_DESCRIPTOR Protocol

To identify the connected peripheral, the kernel submits a 3-stage Control Transfer on Endpoint 0:

### Stage 1: Setup Stage TRB (`TRB_TYPE_SETUP_STAGE = 2`)
- `parameter`: 8-byte USB Standard Device Request:
  - `bmRequestType`: `0x80` (Device-to-Host, Standard, Device recipient)
  - `bRequest`: `0x06` (`GET_DESCRIPTOR`)
  - `wValue`: `(0x01 << 8) | 0x00` (Descriptor Type = Device, Index = 0)
  - `wIndex`: `0x0000`
  - `wLength`: `18` (0x0012)
- `status`: Transfer length = 8 bytes.
- `control`: `TRT = 3` (In Data Stage), `IDT = 1` (Immediate Data).

### Stage 2: Data Stage TRB (`TRB_TYPE_DATA_STAGE = 3`)
- `parameter`: Physical address of 64-byte DMA buffer (`data_buf->phys_addr`).
- `status`: Transfer length = 18 bytes.
- `control`: Direction bit = `1` (IN, device to host).

### Stage 3: Status Stage TRB (`TRB_TYPE_STATUS_STAGE = 4`)
- `parameter`: 0.
- `status`: 0.
- `control`: Direction bit = `0` (OUT handshake), `IOC = 1` (Interrupt on Completion).

### Ringing Doorbell:
The slot doorbell (`DB[slot_id]`) is written with target value `1` (Endpoint 1 = EP0 Bi-directional). The xHCI controller executes the bus transactions, writes the 18 descriptor bytes into the DMA buffer, and generates a Transfer Event.

---

## 6. Descriptor Parsing Results

Upon Transfer Event completion, the 18 bytes in host memory are parsed according to the USB 2.0 / USB 3.0 specification:

```
Byte 00: 0x12 (bLength = 18)
Byte 01: 0x01 (bDescriptorType = DEVICE)
Byte 02-03: 0x0200 (bcdUSB = USB 2.0)
Byte 04: 0x00 (bDeviceClass = Defined in Interface Descriptor)
Byte 05: 0x00 (bDeviceSubClass)
Byte 06: 0x00 (bDeviceProtocol)
Byte 07: 0x40 (bMaxPacketSize0 = 64 bytes)
Byte 08-09: 0x0627 (idVendor = 0x0627)
Byte 10-11: 0x0001 (idProduct = 0x0001)
Byte 12-13: 0x0000 (bcdDevice = 0.00)
Byte 14: 0x01 (iManufacturer string index)
Byte 15: 0x02 (iProduct string index)
Byte 16: 0x00 (iSerialNumber)
Byte 17: 0x01 (bNumConfigurations = 1)
```

In our test execution:
- **Device 1 (Slot 1, Port 5)**: Identified as QEMU USB Tablet / Mouse (Vendor `0x0627`, Product `0x0001`, MaxPacketSize `64`).
- **Device 2 (Slot 2, Port 6)**: Identified as QEMU USB Keyboard (Vendor `0x0627`, Product `0x0001`, MaxPacketSize `64`).
- The multi-device enumeration pipeline successfully isolated, addressed, and retrieved descriptors for both devices without collisions or bus errors.
