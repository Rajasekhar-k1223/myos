# ELSEA OS Sprint 5 Phase 4: xHCI Register and Controller Lifecycle

## 1. Register Architecture and Offsets

The xHCI register space is organized into three major functional domains, mapped into kernel virtual address space:

```
+-------------------------------------------------------------+
| Capability Registers (Read-Only)                            |
| Base: cap_base (Mapped from BAR0)                           |
|   CAPLENGTH   (0x00): Length of capability registers        |
|   HCIVERSION  (0x02): Interface version (e.g., 0x0100)      |
|   HCSPARAMS1  (0x04): MaxSlots, MaxInterrupters, MaxPorts   |
|   HCSPARAMS2  (0x08): Scratchpad Buffers, MaxScratchpad     |
|   HCCPARAMS1  (0x10): 64-bit Addressing (AC64), xECP        |
|   DBOFF       (0x14): Doorbell Array Offset                 |
|   RTSOFF      (0x18): Runtime Register Space Offset         |
+-------------------------------------------------------------+
| Operational Registers (Read/Write)                          |
| Base: op_base = cap_base + CAPLENGTH                        |
|   USBCMD      (0x00): Run/Stop, Controller Reset, IntEnable |
|   USBSTS      (0x04): Halted, Controller Not Ready (CNR)    |
|   PAGESIZE    (0x08): Supported Host Page Sizes             |
|   DNCTRL      (0x14): Device Notification Control           |
|   CRCR        (0x18): Command Ring Control Register (64-bit)|
|   DCBAAP      (0x30): Device Context Base Address Array Ptr |
|   CONFIG      (0x38): Max Device Slots Enabled              |
|   PORTSC[1..n](0x400 + (n-1)*0x10): Port Status and Control |
+-------------------------------------------------------------+
| Runtime Registers                                           |
| Base: rt_base = cap_base + RTSOFF                           |
|   MFINDEX     (0x00): Microframe Index                      |
|   Interrupter 0:                                            |
|     IMAN      (0x20): Interrupter Management (IE, IP)       |
|     IMOD      (0x24): Interrupter Moderation (Interval)     |
|     ERSTSZ    (0x28): Event Ring Segment Table Size         |
|     ERSTBA    (0x30): Event Ring Segment Table Base Address |
|     ERDP      (0x38): Event Ring Dequeue Pointer (64-bit)   |
+-------------------------------------------------------------+
| Doorbell Registers                                          |
| Base: db_base = cap_base + DBOFF                            |
|   DB[0]       (0x00): Host Controller Command Doorbell      |
|   DB[1..255]  (n * 4): Device Slot Doorbell Array           |
+-------------------------------------------------------------+
```

---

## 2. Controller Reset & Synchronization Lifecycle

Before the controller can be programmed, it must be placed into a known quiescent state following the specification lifecycle:

### Step 1: Halt Controller
Software inspects `USBSTS.HCH` (Halted bit 0). If `HCH == 0` (running), software clears `USBCMD.RS` (Run/Stop bit 0) to request controller halt. Software polls `USBSTS.HCH` until it becomes `1` (or timeout).

### Step 2: Issue Host Controller Reset (`HCRST`)
Software writes `1` to `USBCMD.HCRST` (bit 1). The hardware resets internal state engines, clearing registers and setting `USBSTS.CNR` (Controller Not Ready bit 11) to `1`.

### Step 3: Wait for `USBSTS.CNR == 0`
Software polls `USBSTS.CNR` with a bounded timeout (up to 50 ms). When `CNR == 0`, the reset is complete and internal registers are safe to configure.

### Step 4: Configure Geometry
- `CONFIG`: Write `max_slots` to bits 7:0 to enable device slot management.
- `DCBAAP`: Write physical base address of the Device Context Base Address Array.
- `CRCR`: Write physical base address of the Command Ring with Ring Cycle State (`RCS = 1`, bit 0).
- `ERSTSZ`: Set number of event ring segments (1 segment).
- `ERSTBA`: Write physical base address of Event Ring Segment Table.
- `ERDP`: Write physical base address of Event Ring with Event Handler Busy bit cleared (`EHB = 1` writes clear the bit).

### Step 5: Start Controller (`USBCMD.RS = 1`)
Software writes `1` to `USBCMD.RS`. Software polls `USBSTS.HCH` until it reads `0` (running).

At this stage, the xHCI host controller is fully live, processing command TRBs and generating event TRBs.
