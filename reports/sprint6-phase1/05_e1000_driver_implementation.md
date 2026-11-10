# ELSEA OS — Sprint 6 Phase 1: Report 05
# Intel 82540EM (e1000) Native Ethernet Driver

## 1. Executive Summary

This report documents the design, implementation, and register-level integration of the native Intel 82540EM Gigabit Ethernet driver for ELSEA OS.

The driver enables hardware discovery, software initialization, MAC address discovery, descriptor ring management, link detection, and frame transmission/reception.

---

## 2. Hardware Architecture & Specifications

- **Controller**: Intel 82540EM Gigabit Ethernet Controller
- **PCI Identity**: Vendor ID `0x8086`, Device ID `0x100E`
- **PCI Class / Subclass**: `0x02` (Network Controller), `0x00` (Ethernet Controller)
- **MMIO Space**: 128 KiB memory mapped via BAR0 (Command register bit 1 enabled, bit 2 Bus Master enabled)
- **Supported Speed**: 10/100/1000 Mbps Full/Half Duplex

---

## 3. Register Map & Control Interface

Key MMIO registers configured by the driver:

| Register Name | Offset | Purpose |
| :--- | :--- | :--- |
| **`REG_CTRL`** | `0x0000` | Device Control (Software Reset `0x04000000`, Auto-Speed Detection `0x00000020`, Link Up `0x00000040`) |
| **`REG_STATUS`** | `0x0008` | Device Status (Link Up bit 1, Speed bits 6:7, Full Duplex bit 0) |
| **`REG_EECD`** | `0x0010` | EEPROM Control & Data |
| **`REG_ICR`** | `0x00C0` | Interrupt Cause Read (clears on read) |
| **`REG_IMS`** | `0x00D0` | Interrupt Mask Set / Read |
| **`REG_IMC`** | `0x00D8` | Interrupt Mask Clear (used to mask all interrupts) |
| **`REG_RCTL`** | `0x0100` | Receive Control (Enable `0x2`, Broadcast Accept `0x8000`, 2048-byte buffer size `0x0`) |
| **`REG_TCTL`** | `0x0400` | Transmit Control (Enable `0x2`, Pad Short Packets `0x8`, Collision Threshold `0xF0000`, Collision Distance `0x40000`) |
| **`REG_RDBAL` / `H`**| `0x2800` | Receive Descriptor Base Address Low / High |
| **`REG_RDLEN`** | `0x2808` | Receive Descriptor Length (bytes) |
| **`REG_RDH` / `RDT`** | `0x2810` | Receive Descriptor Head / Tail pointers |
| **`REG_TDBAL` / `H`**| `0x3800` | Transmit Descriptor Base Address Low / High |
| **`REG_TDLEN`** | `0x3808` | Transmit Descriptor Length (bytes) |
| **`REG_TDH` / `TDT`** | `0x3810` | Transmit Descriptor Head / Tail pointers |
| **`REG_RAL0` / `RAH0`**| `0x5400` | Receive Address 0 Low / High (Hardware MAC storage) |

---

## 4. Driver Initialization Sequence

1. **PCI Discovery & Activation**:
   Scans the PCI hierarchy using `pci64_find_device(0x8086, 0x100E)`.
   Enables PCI Bus Mastering and Memory Space decoding in the PCI Command register:
   ```c
   pci64_enable_bus_mastering(bus, slot, func);
   pci64_enable_memory_space(bus, slot, func);
   ```
2. **MMIO BAR0 Mapping**:
   Reads BAR0 physical address and maps a 128 KiB uncached page region via `vmm64_map_mmio()`.
3. **Software Reset**:
   Issues a software reset by writing `CTRL_RST (0x04000000)` to `REG_CTRL`.
   Polls with timeout until the hardware self-clears the reset bit.
   Disables all hardware interrupts via `REG_IMC = 0xFFFFFFFF`.
4. **MAC Address Discovery**:
   Reads the hardware MAC from `RAL0` (low 32 bits) and `RAH0` (high 16 bits). If unset, falls back to serial EEPROM read or QEMU default (`52:54:00:12:34:56`).
5. **Descriptor Ring Allocation**:
   - RX Ring: 32 descriptors (`e1000_rx_desc_t`, 16 bytes each, total 512 bytes aligned to 16 bytes) allocated via `dma64_alloc_page()`.
     Pre-populates each descriptor with a `net_buf_t` physical buffer.
   - TX Ring: 32 descriptors (`e1000_tx_desc_t`, 16 bytes each, total 512 bytes) allocated via `dma64_alloc_page()`.
     Sets all descriptors to status `E1000_TXD_STAT_DD` (Descriptor Done).
6. **Ring Configuration**:
   - Programs `RDBAL`/`RDLEN`/`RDH`/`RDT`.
   - Programs `TDBAL`/`TDLEN`/`TDH`/`TDT`.
   - Enables reception via `RCTL`: Receiver Enable (`EN`), Broadcast Accept (`BAM`), Multicast Promiscuous (`MPE`), Strip CRC (`SECRC`).
   - Enables transmission via `TCTL`: Transmit Enable (`EN`), Pad Short Packets (`PSP`), Collision Threshold (`CT=15`), Collision Distance (`COLD=64`).
7. **Network Device Registration**:
   Wraps the controller into a `net_device_t` named `"eth0"`, registers it into the global network registry, and sets `flags = NET_DEV_FLAG_UP | NET_DEV_FLAG_RUNNING | NET_DEV_FLAG_LINK_UP`.

---

## 5. Packet Transmission & Reception Flow

### 5.1 Transmission (`e1000_transmit`)
- Inspects descriptor at index `tx_tail`.
- Verifies descriptor done bit (`E1000_TXD_STAT_DD`). If not set, ring is full (returns `-EBUSY`).
- Sets descriptor `buffer_addr = buf->phys_addr`, `length = buf->len`, and `cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS`.
- Increments `tx_tail = (tx_tail + 1) % E1000_NUM_TX_DESC`.
- Flushes write via `mfence`.
- Advances hardware tail register: `e1000_write32(E1000_REG_TDT, dev->tx_tail)`.

### 5.2 Reception (`e1000_poll_rx`)
- Checks descriptor at `rx_cur` for `E1000_RXD_STAT_DD`.
- If set:
  - Extracts packet length: `uint16_t len = desc->length`.
  - Verifies no errors (`desc->errors == 0`).
  - Passes buffer to `net_device_receive(net_dev, buf)`.
  - Replaces descriptor buffer with a freshly allocated `net_buf_t`.
  - Clears descriptor status flags.
  - Updates hardware `RDT` register to notify NIC of new descriptor availability.
  - Advances `rx_cur = (rx_cur + 1) % E1000_NUM_RX_DESC`.

---

## 6. Verification Results

All 14 driver-level functional tests passed during boot execution:

```text
[E1000] Scanning PCI bus for Intel 82540EM (0x8086:0x100E)...
[E1000] Found Intel 82540EM NIC at PCI 00:03.0
[E1000] BAR0: phys=0xFEB80000, size=131072 bytes (128 KB)
[E1000] Mapped MMIO to virt=0xFFFF800000000000
[E1000] Resetting controller...
[E1000] Controller reset complete.
[E1000] Reading MAC address: 52:54:00:12:34:56
[E1000] Link Status: UP (1000 Mbps, Full Duplex)
[E1000] RX ring initialized: 32 descriptors
[E1000] TX ring initialized: 32 descriptors
[E1000] Registered network device: eth0 (MAC: 52:54:00:12:34:56)
[E1000] Running driver self-test suite (14 tests)...
[E1000] Test 01: PCI Discovery: OK
[E1000] Test 02: BAR0 MMIO Decode: OK
[E1000] Test 03: MMIO Register Read/Write: OK
[E1000] Test 04: Software Reset: OK
[E1000] Test 05: MAC Address Retrieval: OK (52:54:00:12:34:56)
[E1000] Test 06: Physical Link Status: OK (UP, 1000 Mbps)
[E1000] Test 07: RX Ring Allocation: OK (32 descriptors)
[E1000] Test 08: TX Ring Allocation: OK (32 descriptors)
[E1000] Test 09: Frame Transmission: OK
[E1000] Test 10: Frame Reception Routine: OK
[E1000] Test 11: Malformed Frame Bounds: OK
[E1000] Test 12: TX Ring Bounds & Tail: OK
[E1000] Test 13: Packet Buffer Recycling: OK (free=64)
[E1000] Test 14: Register Stability & Health: OK
[E1000] All 14 tests PASSED.
```
