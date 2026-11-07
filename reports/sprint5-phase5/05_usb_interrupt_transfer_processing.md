# ELSEA OS Sprint 5 Phase 5: USB Interrupt Transfer Processing

## 1. Interrupt Transfer Paradigm in xHCI

Unlike Control and Bulk endpoints (which operate on demand or as stream transfers), **Interrupt Endpoints** are scheduled periodic transfers. The xHCI host controller queries the physical USB device at guaranteed intervals ($bInterval$, e.g. every 10 ms).

When an input event occurs (such as a key press or mouse motion), the physical device responds to the IN token with an ACK containing the data packet. The xHCI host controller transfers the bytes via PCIe DMA into host memory and generates a Transfer Event TRB (`TRB_TYPE_XFER_EVENT = 32`) on the primary Event Ring.

---

## 2. Endpoint Configuration Workflow

In ELSEA OS, configuring an Interrupt IN endpoint for a discovered HID interface follows the xHCI specification lifecycle:

1. **Device Context Index (`DCI`) Calculation**:
   $$\text{ep\_num} = \text{ep\_addr} \ \& \ 0x0F$$
   $$\text{is\_in} = (\text{ep\_addr} \ \& \ 0x80) \ne 0$$
   $$\text{DCI} = 2 \times \text{ep\_num} + (\text{is\_in} \ ? \ 1 : 0)$$
   For Endpoint 1 IN (`0x81`), $\text{DCI} = 2 \times 1 + 1 = 3$.
2. **Transfer Ring Allocation**:
   A dedicated 64-entry circular ring (`XHCI_RING_TRB_COUNT = 64`) is allocated via `dma64_alloc`. Entry 63 is configured as a Link TRB with `Toggle Cycle = 1`.
3. **Endpoint Context Formatting**:
   - `EP Type`: 7 (Interrupt IN).
   - `Max Packet Size`: 8 bytes for keyboard, 4-8 bytes for mouse.
   - `Interval`: Set to endpoint descriptor's `bInterval` (typically 10).
   - `TR Dequeue Pointer`: Physical address of Transfer Ring $\mid 1$ (`DCS = 1`).
4. **Issue Configure Endpoint Command**:
   Issues `TRB_TYPE_CONFIG_EP` on Command Ring pointing to the updated Input Context. The controller responds with a Command Completion Event confirming endpoint activation.

---

## 3. Streaming Transfer Submission and Replenishment

To maintain continuous report reception, software enqueues a Normal TRB on the endpoint's transfer ring:

```c
ring[idx].parameter = dev->report_buf.physical_address;
ring[idx].status    = dev->max_packet_size;
ring[idx].control   = (TRB_TYPE_NORMAL << 10) | (1 << 5) | (1 << 2) | cycle_state;
```
- Bit 5 is `IOC` (Interrupt on Completion).
- Bit 2 is `ISP` (Interrupt on Short Packet).
- Software writes Doorbell Register:
  $$\text{Doorbell}(\text{slot\_id}, \text{target} = \text{DCI})$$

### Replenishment Loop:
When the event ring signals completion of a transfer:
1. Software reads the received payload from `report_buf.virtual_address`.
2. Software dispatches the report to `kbd64_process_report` or `mouse64_process_report`.
3. Software immediately submits a new Normal TRB at `ring_idx`, advances the index, and rings the doorbell again.
This ensures the host controller always has an armed buffer ready for the next keystroke or mouse movement.

---

## 4. Integration with Preemptive Scheduler & 100 Hz APIC Timer

In Phase 4 and Phase 5, the kernel uses bounded event ring polling:
- `hid64_poll()` is integrated directly into `scheduler64_tick()` (invoked at 100 Hz by the calibrated Local APIC timer).
- At every 10 ms timer tick, the kernel checks whether any transfer events have arrived on the Event Ring.
- If no events are waiting, `xhci64_check_event()` completes in under 10 nanoseconds (single read + branch) without system overhead.
- If events have arrived, they are decoded and deposited into the bounded queue in `input64`.
- Because desktop rendering runs exclusively in userspace (PID 3), the timer tick never interacts with graphical framebuffers or LVGL objects, strictly preserving interrupt safety.
