# ELSEA OS Sprint 5 Phase 4: Interrupt and Event Processing

## 1. Event Processing Paradigms: Polling vs Interrupt-Driven

The xHCI architecture decouples command and transfer submission from event completion. When the host controller completes a command TRB, encounters a transfer condition, or detects a root port status change, it formats a 16-byte Event TRB and appends it to the Event Ring.

In ELSEA OS, event processing is designed with dual-mode operational capability:
1. **Synchronous Bounded Polling**: Used during early kernel boot and device enumeration to ensure determinism and zero dependency on preemption state.
2. **Asynchronous Interrupt Notification**: Designed to integrate with the native Local APIC / IOAPIC architecture established in Sprint 5 Phase 3.

---

## 2. Event Ring Dequeue and Acknowledgment Mechanics

### Cycle Bit Checking:
The hardware writes an event TRB into `event_ring[event_dequeue_idx]` and sets bit 0 (`Cycle Bit`) equal to `event_cycle_state`.
The software consumer evaluates readiness:
```c
volatile xhci_trb_t* trb = &s_event_ring[s_event_dequeue_idx];
if ((trb->control & 1) != s_event_cycle_state) {
    // Event not yet written by hardware
    return false;
}
```

### Event Ring Dequeue Pointer (`ERDP`) Acknowledgment:
Once an event is consumed by software, the hardware requires acknowledgment to free internal FIFO buffers:
- Software increments `s_event_dequeue_idx`.
- If `s_event_dequeue_idx == EVENT_RING_SIZE` (64):
  - `s_event_dequeue_idx = 0`
  - `s_event_cycle_state ^= 1` (Invert expected cycle bit).
- Software writes the new dequeue address to the Interrupter 0 `ERDP` register:
  $$\text{ERDP} = \text{phys\_addr}(s\_event\_ring[s\_event\_dequeue\_idx]) \mid \text{XHCI\_ERDP\_EHB}$$
- Setting the **Event Handler Busy (`EHB`) bit (bit 3)** in the write clears the condition, allowing the hardware to issue subsequent interrupts.

---

## 3. Event Types Handled

The driver handles the following TRB event types:

| Event Type ID | Constant | Description |
| :---: | :--- | :--- |
| **32** | `TRB_TYPE_TRANSFER_EVENT` | Data transfer completed on endpoint ring (Setup/Data/Status completion) |
| **33** | `TRB_TYPE_CMD_COMPLETION` | Host controller completed a Command Ring TRB (`Enable Slot`, `Address Device`, etc.) |
| **34** | `TRB_TYPE_PORT_STATUS_CHANGE` | Root port connect status, reset, or link state change detected |
| **35** | `TRB_TYPE_BANDWIDTH_REQUEST` | Bandwidth renegotiation request (acknowledged/ignored) |
| **37** | `TRB_TYPE_HOST_CONTROLLER_EVENT` | Controller-level errors or state change |

### Completion Code Verification:
Bits 31:24 of `event.status` report the completion status:
- `1` = `TRB_COMP_SUCCESS` (Normal success)
- `4` = `TRB_COMP_TX_ERR` (USB transaction error / CRC / timeout)
- `5` = `TRB_COMP_STALL_ERR` (Endpoint stalled / STALL handshake)
- `17` = `TRB_COMP_NO_SLOTS_AVAILABLE`

---

## 4. Local APIC and IOAPIC Interrupt Readiness

Sprint 5 Phase 3 established centralized interrupt routing (`src/arch/x86_64/interrupts/apic64.h` and `ioapic64.h`). The xHCI controller is ready for full interrupt activation:

1. **Interrupter Management (`IMAN`)**:
   Bit 0 is `Interrupt Pending (IP)`, bit 1 is `Interrupt Enable (IE)`. Setting `IMAN.IE = 1` enables the hardware interrupter to signal the CPU.
2. **Interrupter Moderation (`IMOD`)**:
   Limits interrupt frequency (e.g. 1 ms intervals) to eliminate interrupt flooding.
3. **Interrupt Pin Routing**:
   The PCI discovery engine reported that the xHCI controller at `0:3.0` wires `Interrupt Pin 1` (`INTA#`), which maps through the ACPI MADT / IOAPIC Redirection Table to GSI 11.
4. **MSI / MSI-X Capability**:
   The xHCI PCI capability chain exposes standard MSI and MSI-X capabilities. In future sprints, MSI-X will be programmed directly with an assigned Local APIC vector (e.g. Vector `0x50`), routing USB completion interrupts directly to the BSP or target AP without passing through legacy pin IOAPIC redirection.
