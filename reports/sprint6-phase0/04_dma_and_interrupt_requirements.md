# ELSEA OS – Sprint 6 Phase 0: Report 04
# Network DMA Buffer Management & Interrupt Architecture

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Hardware Focus:** Intel 82540EM (e1000) & Native Interrupt Dispatch  

---

## 1. DMA Memory Architecture for Networking

High-speed packet processing requires a dedicated DMA memory architecture that coordinates descriptor rings and packet payload buffers without memory fragmentation or CPU cache thrashing.

```
+-------------------------------------------------------------------------+
| Physical Memory (< 4 GiB, Allocated via dma64_alloc)                    |
|                                                                         |
| +-------------------------+       +-----------------------------------+ |
| | RX Descriptor Ring      | ----> | RX Packet Buffer Pool             | |
| | (128 entries x 16 bytes)|       | (128 buffers x 2048 bytes = 256K) | |
| +-------------------------+       +-----------------------------------+ |
|                                                                         |
| +-------------------------+       +-----------------------------------+ |
| | TX Descriptor Ring      | ----> | TX Packet Buffer Pool             | |
| | (64 entries x 16 bytes) |       | (64 buffers x 2048 bytes = 128K)  | |
| +-------------------------+       +-----------------------------------+ |
+-------------------------------------------------------------------------+
```

---

## 2. Descriptor Ring Layout & Geometry

### 2.1 Receive Descriptor Ring (Legacy e1000 Format)
Each descriptor is 16 bytes, defined according to the Intel 8254x specification:

```c
typedef struct {
    uint64_t buffer_addr;    /* Physical address of 2048-byte packet buffer */
    uint16_t length;         /* Packet length written by controller */
    uint16_t checksum;       /* Checksum value if offload enabled */
    uint8_t  status;         /* Descriptor status: DD (bit 0), EOP (bit 1) */
    uint8_t  errors;         /* Error flags: RXE, IPE, TCPE */
    uint16_t special;        /* VLAN tag / reserved */
} __attribute__((packed, aligned(16))) e1000_rx_desc_t;
```

- **Ring Capacity:** 128 descriptors.
- **Ring Buffer Size:** $128 \times 16\text{ bytes} = 2048\text{ bytes}$ (fits in a single physical page, 16-byte aligned).
- **Base Register Programming:**
  - `RDBAL`: Lower 32 bits of physical ring address.
  - `RDBAH`: Upper 32 bits (0 for 32-bit DMA).
  - `RDLEN`: $128 \times 16 = 2048$.
  - `RDH`: Hardware Head pointer.
  - `RDT`: Software Tail pointer (set to 127 initially to indicate full ring available).

### 2.2 Transmit Descriptor Ring
Each descriptor is 16 bytes:

```c
typedef struct {
    uint64_t buffer_addr;    /* Physical address of packet to transmit */
    uint16_t length;         /* Length of packet in bytes */
    uint8_t  cso;            /* Checksum offset */
    uint8_t  cmd;            /* Command: EOP (bit 0), IFCS (bit 1), RS (bit 3) */
    uint8_t  status;         /* Status: DD (bit 0) */
    uint8_t  css;            /* Checksum start */
    uint16_t special;        /* Reserved */
} __attribute__((packed, aligned(16))) e1000_tx_desc_t;
```

- **Ring Capacity:** 64 descriptors.
- **Ring Buffer Size:** $64 \times 16\text{ bytes} = 1024\text{ bytes}$ (16-byte aligned).
- **Base Register Programming:**
  - `TDBAL`: Lower 32 bits of physical ring address.
  - `TDBAH`: Upper 32 bits.
  - `TDLEN`: $64 \times 16 = 1024$.
  - `TDH`: Hardware Head pointer.
  - `TDT`: Software Tail pointer.

---

## 3. Cache Coherence & Memory Ordering

To prevent race conditions between the CPU and the PCI bus-mastering network controller:
1. **Uncached MMIO Registers:** All e1000 control registers are mapped via `vmm64_map_mmio()` with `PAGE_PWT | PAGE_PCD` (Cache-Disable).
2. **Memory Barriers:** Before advancing the Tail registers (`RDT` or `TDT`), the driver must issue a full hardware memory barrier (`mfence` or `asm volatile("" ::: "memory")`) to guarantee that all descriptor buffer addresses and command flags are flushed from CPU store buffers.

---

## 4. Interrupt Architecture & ISR Design

### 4.1 Interrupt Routing from PCI to IOAPIC
1. Read PCI Configuration Register `0x3C` (Interrupt Line and Interrupt Pin).
2. Typically in QEMU, the e1000 is assigned PCI INT A on IRQ 11.
3. The kernel routes GSI 11 via IOAPIC:
   ```c
   ioapic64_route_gsi(11, IRQ_VECTOR_ETH0 /* e.g. 0x2B / 43 */, 0 /* BSP */,
                      true /* active low */, true /* level triggered */, false /* unmasked */);
   ```
4. Register the handler in the IDT table via:
   ```c
   interrupt_register(43, e1000_interrupt_handler, "Intel e1000 NIC");
   ```

### 4.2 Top-Half vs Bottom-Half Strategy
To maintain low latency and prevent interrupt starvation:
- **Top-Half (Hardware ISR):**
  1. Read Interrupt Cause Read (`ICR`) register. This automatically acknowledges and clears the interrupt on the e1000 controller.
  2. If bit 7 (`RXT0` - Receiver Timer / Packet Received) is set:
     - Flag packet availability in the driver's atomic event bitmask.
  3. If bit 0 (`TXDW` - Transmit Descriptor Written Back) is set:
     - Mark completed TX buffers for reclamation.
  4. Automatically issue `apic64_eoi()` via the central interrupt dispatcher.
- **Bottom-Half (Deferred Protocol Processing):**
  - Processing packets (ARP resolution, TCP checksumming, socket waking) executes outside the hardware interrupt context, either:
    - In a dedicated kernel worker thread, or
    - Synchronously during scheduler yield / timer tick dispatch.
  - This prevents high-rate packet floods from starving the interactive GUI or scheduler.

### 4.3 Bounded Polling & Interrupt Moderation
- Under heavy load, the driver can enable **Interrupt Throttle Rate (ITR)**:
  Programs the e1000 `ITR` register to cap maximum interrupts per second (e.g. 8000 interrupts/sec = 125 $\mu$s moderation interval).
- If packet reception occurs during boot or pre-interrupt diagnostics, the driver provides a synchronous polling fallback: checking `STATUS.DD` in bounded loops.
