# ELSEA OS Sprint 5 Phase 4: DCBAA, Command and Event Rings

## 1. Device Context Base Address Array (DCBAA)

The DCBAA is an array of 64-bit physical memory pointers located in host RAM. Each entry points to the Device Context structure for an active USB device slot:
- Entry `0`: Pointer to the **Scratchpad Buffer Array** (if `MaxScratchpadBuffers > 0` in `HCSPARAMS2`), or `0` if none required.
- Entries `1 .. MaxSlotsEn`: Pointer to the Output Device Context for Slot ID `1 .. n`.

### Alignment and Memory Allocation
The xHCI specification mandates that the DCBAA be aligned to a 64-byte boundary. In ELSEA OS, `dma64_alloc` allocates 1 page (4096 bytes, aligned to 4096 bytes) initialized to zero.
- Table capacity: up to 256 slot entries (2048 bytes).
- Scratchpad Allocation:
  - `HCSPARAMS2` bits 31:27 and 25:21 define `MaxScratchpadBuffers`.
  - In QEMU and modern Intel platforms where scratchpad buffers are requested, an array of 64-bit pointers is allocated, with each entry pointing to a dedicated 4 KiB physical page. The pointer array address is stored in `DCBAA[0]`.

---

## 2. Command Ring Architecture and TRBs

The Command Ring is a circular ring buffer of 16-byte Transfer Request Blocks (TRBs) used by the OS kernel to issue commands to the xHCI host controller.

### Generic TRB Structure (16 bytes):
```c
typedef struct {
    uint64_t parameter;  /* 64-bit command parameter or buffer pointer */
    uint32_t status;     /* Status / length / transfer flags */
    uint32_t control;    /* TRB Type (bits 15:10), Flags, Cycle Bit (bit 0) */
} __attribute__((packed)) xhci_trb_t;
```

### Ring Topology & Link TRB:
ELSEA OS allocates a 64-entry Command Ring (1024 bytes) via `dma64_alloc`:
- Entries `0 .. 62`: Usable Command TRBs (e.g. `ENABLE_SLOT`, `ADDRESS_DEVICE`, `CONFIGURE_ENDPOINT`, `NOOP`).
- Entry `63`: **Link TRB** (`TRB_TYPE_LINK = 6`).
  - `parameter`: Points back to physical base address of Entry 0.
  - `control`: Bit 1 (`Toggle Cycle`) is set to `1`.
  - When the hardware completes TRB 62 and advances to TRB 63, it follows the pointer back to Entry 0 and automatically inverts its internal cycle state expectation.
- Producer state: The kernel maintains `cmd_enqueue_idx` and `cmd_cycle_state` (initialized to `1`). When enqueuing, software writes `control` with `cycle_state` as the final field, issues a memory fence (`mfence`), rings Doorbell 0, and increments `cmd_enqueue_idx`. If index reaches 63, software updates Link TRB's cycle bit and wraps around to 0, toggling `cmd_cycle_state`.

---

## 3. Event Ring and Event Ring Segment Table (ERST)

The Event Ring delivers asynchronous notifications, command completions, and transfer status back to the operating system.

### ERST Layout:
The Event Ring Segment Table describes one or more contiguous event ring memory segments:
```c
typedef struct {
    uint64_t ring_segment_base_address; /* 64-byte aligned physical base */
    uint16_t ring_segment_size;         /* Number of TRB entries (e.g. 64) */
    uint16_t reserved1;
    uint32_t reserved2;
} __attribute__((packed)) xhci_erst_entry_t;
```
ELSEA OS allocates:
1. `event_ring`: 64 TRBs (1024 bytes) via `dma64_alloc`.
2. `erst`: 1 entry pointing to `event_ring.phys_addr` with size `64`.
3. Programs Runtime registers for Interrupter 0:
   - `ERSTSZ = 1`
   - `ERSTBA = erst.phys_addr`
   - `ERDP = event_ring.phys_addr | XHCI_ERDP_EHB` (writing bit 3 clears Event Handler Busy).

### Consumer State & Cycle Bit Synchronization:
- In the Event Ring, the **hardware is the producer** and the **kernel is the consumer**.
- The hardware sets the `Cycle Bit` (bit 0 of `control`) equal to its current internal cycle state when writing an event TRB.
- The kernel maintains `event_cycle_state` (initialized to `1`).
- Polling check: An event TRB is valid and ready if:
  $$(\text{trb.control} \ \& \ 1) == \text{event\_cycle\_state}$$
- When reading an event, the dequeue pointer advances. When index reaches 64, it wraps to 0 and toggles `event_cycle_state`.
- The kernel updates the hardware `ERDP` register after consuming events, informing the controller that event slots have been freed.
