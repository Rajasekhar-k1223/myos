# ELSEA OS Sprint 5 Phase 4: xHCI PCI Discovery and Initialization

## 1. PCI Discovery Architecture

The Extensible Host Controller Interface (xHCI) is the universal USB 3.x/2.0/1.1 host controller standard found on all modern UEFI systems. Under the PCI Local Bus Specification, xHCI controllers are identified by specific class programming codes:
- **Base Class**: `0x0C` (Serial Bus Controller)
- **Subclass**: `0x03` (Universal Serial Bus)
- **Programming Interface (Prog-IF)**: `0x30` (USB 3.x xHCI Controller)

In ELSEA OS, `src/arch/x86_64/drivers/usb/xhci64.c` interfaces with `pci64` to identify the controller across all buses (0 to 255), devices (0 to 31), and functions (0 to 7):

```c
pci_dev_info_t dev;
if (!pci64_find_device_by_class(0x0C, 0x03, 0x30, &dev)) {
    // Controller discovered at dev.bus, dev.dev, dev.func
}
```

On test execution (QEMU platform), the controller is discovered at `0:3.0` with Vendor `0x1B36` (Red Hat / QEMU) and Device `0x000D`. On bare-metal Intel Core Ultra 7 255H platforms, it is discovered on Bus 0 Function 0 as Intel Corporation Lunar Lake / Arrow Lake USB 3.2 Gen 2x1 xHCI Controller (Vendor `0x8086`).

---

## 2. BAR0 Decoding and MMIO Mapping

1. **64-bit BAR0 Structure**:
   xHCI controllers expose their complete register set through Base Address Register 0 (BAR0). Because xHCI controllers typically require 64-bit address decoders, BAR0 (offset `0x10`) and BAR1 (offset `0x14`) form a 64-bit memory space descriptor:
   - Bit 0 is `0` (Memory space).
   - Bits 2:1 are `10b` (64-bit address window).
   - Bit 3 is `0` (Non-prefetchable).
   - Base physical address is extracted:
     $$\text{bar\_phys} = (\text{BAR1} \ll 32) \mid (\text{BAR0} \ \& \ \sim 0x0F)$$
2. **Dynamic MMIO Page Table Mapping**:
   The physical MMIO address (e.g. `0xC0004000` in QEMU, or high MMIO above 4 GiB on Arrow Lake-H) is mapped into the kernel's dedicated virtual MMIO window using `vmm64_map_mmio()`:
   $$\text{cap\_base} = \text{vmm64\_map\_mmio}(\text{bar\_phys}, 0x10000)$$
   The mapping enforces `PAGE_PCD` and `PAGE_PWT` (Uncacheable) page table attributes to ensure direct, unbuffered hardware register transactions.

---

## 3. PCI Configuration Write & Bus Master Enablement

A common pitfall in OS development is failing to activate the PCI Command Register. Without Bus Mastering enabled, the controller is hardware-prohibited from issuing DMA read and write transactions on the PCIe bus.

ELSEA OS implements native PCI configuration write operations in `pci64`:
- `pci64_write_config_32(bus, slot, func, offset, val)`
- `pci64_write_config_16(bus, slot, func, offset, val)`
- `pci64_write_config_8(bus, slot, func, offset, val)`
- `pci64_enable_bus_master(bus, slot, func)`

The activation sequence:
```c
uint16_t cmd = pci64_read_config_16(bus, dev, func, PCI_REG_COMMAND);
cmd |= (PCI_COMMAND_IO | PCI_COMMAND_MEMORY | PCI_COMMAND_BUS_MASTER);
pci64_write_config_16(bus, dev, func, PCI_REG_COMMAND, cmd);
```
This grants the xHCI host controller explicit authority to initiate DMA bursts into host physical memory.

---

## 4. BIOS-to-OS Ownership Handoff (`xECP`)

Modern UEFI firmware initially controls the xHCI controller for boot-time keyboard and mouse services. Before an OS driver can safely reset or program the controller, ownership must be negotiated through the xHCI Extended Capabilities pointer (`xECP`):

1. **`xECP` Offset Discovery**:
   Extracted from bits 31:16 of Capability Register `HCCPARAMS1`:
   $$\text{xecp\_offset} = (\text{HCCPARAMS1} \gg 16) \ll 2$$
2. **Extended Capability Traversal**:
   Starting at `bar_phys + xecp_offset`, capabilities are traversed as a linked list:
   - Offset `0x00`: Capability ID (Byte 0), Next Pointer (Byte 1, dword offset), OS Semaphore (Byte 2), BIOS Semaphore (Byte 3).
   - If Capability ID is `0x01` (USB Legacy Support), handoff is performed.
3. **Semaphore Negotiation**:
   - Software writes `1` to bit 24 (OS Owned Semaphore).
   - Software polls bit 16 (BIOS Owned Semaphore) until cleared to `0` by firmware (or timeout after 100 ms).
   - Software disables legacy SMI routing by clearing the USB Legacy Support Control/Status Register (offset `0x04`).

On completion, ELSEA OS assumes exclusive, uncompromised control of the physical USB hardware.
