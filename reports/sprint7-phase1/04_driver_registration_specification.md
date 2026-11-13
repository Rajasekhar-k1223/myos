# ELSEA OS – Sprint 7 Phase 1: Engineering Report 04
# Driver Registration & Integration Specification

## 1. Driver Model Interface (`device_driver_t`)

All hardware drivers register with `devmgr64` via `src/arch/x86_64/devmgr/driver64.h`:

```c
typedef struct device_driver {
    char        name[32];             /* Driver identifier (e.g. "e1000", "nvme") */
    char        version[16];          /* Driver version string (e.g. "1.0.0") */
    dev_class_t target_class;         /* Target device class (DEV_CLASS_NETWORK, etc.) */
    uint32_t    flags;                /* Driver flags (e.g. DRV_FLAG_AUTOPROBE) */

    /* Probe candidate device; returns match score (0 = no match, >0 = affinity score) */
    int (*probe)(device_node_t* dev);

    /* Attach driver to device node and initialize hardware state */
    int (*attach)(device_node_t* dev);

    /* Detach driver and release hardware resources */
    int (*detach)(device_node_t* dev);

    /* Query operational health status */
    int (*health)(device_node_t* dev);

    /* Power management callbacks */
    int (*suspend)(device_node_t* dev);
    int (*resume)(device_node_t* dev);
} device_driver_t;
```

## 2. Integrated Drivers (Wrapping Existing Drivers)

To eliminate any risk of double-initialization or hardware race conditions, `devmgr64` integrates existing, working driver subsystems through non-destructive wrapper structures:

### 2.1 Intel 82540EM Gigabit Ethernet (`e1000`)
- **Target Class**: `DEV_CLASS_NETWORK`
- **Probe Match**: Vendor ID `0x8086`, Device ID `0x100E` (Score: 100).
- **Integration**: Wraps `e1000_64.c`. Verifies MMIO BAR0 base address, 32-descriptor RX/TX rings, and link state. Returns 0 on attach, marking the device `ACTIVE`.

### 2.2 NVM Express High-Speed Storage (`nvme`)
- **Target Class**: `DEV_CLASS_STORAGE`
- **Probe Match**: PCI Class `0x01`, Subclass `0x08` (Score: 90).
- **Integration**: Wraps `nvme64.c`. Verifies admin and I/O submission/completion queues and namespaces.

### 2.3 Serial ATA 1.3 Controller (`ahci`)
- **Target Class**: `DEV_CLASS_STORAGE`
- **Probe Match**: PCI Class `0x01`, Subclass `0x06` (Score: 90).
- **Integration**: Wraps `ahci64.c`. Confirms FIS receive areas and command tables for connected SATA disks.

### 2.4 USB 3.0 Extensible Host Controller (`xhci`)
- **Target Class**: `DEV_CLASS_SERIAL_BUS`
- **Probe Match**: PCI Class `0x0C`, Subclass `0x03`, Prog-IF `0x30` (Score: 95).
- **Integration**: Wraps `xhci64.c`. Tracks MMIO capability and operational registers, and USB root ports.

### 2.5 USB Human Interface Device (`usb_hid`)
- **Target Class**: `DEV_CLASS_INPUT`
- **Probe Match**: Class `DEV_CLASS_INPUT` with bus type `BUS_TYPE_USB` (Score: 80).
- **Integration**: Wraps `hid64.c`. Binds keyboard and mouse endpoints.

### 2.6 UEFI GOP Linear Framebuffer (`gop_fb`)
- **Target Class**: `DEV_CLASS_DISPLAY`
- **Probe Match**: Class `DEV_CLASS_DISPLAY` (Score: 80).
- **Integration**: Wraps `gfx64.c`. Binds display controller and tracks the 0xFD000000 linear framebuffer VRAM MMIO range.

## 3. Unbound Device Policy

When no registered driver claims a discovered hardware device (such as host bridges or generic peripherals), `devmgr64` explicitly sets:
- `dev->driver_name = "UNBOUND"`
- `dev->driver_bound = false`
- `dev->state = DEV_STATE_IDENTIFIED` (or `DEV_STATE_RESOURCES_ASSIGNED`)
- `dev->diagnostic_msg = "No driver registered for device"`

Generic fallback drivers and dangerous trial probes are strictly prohibited.
