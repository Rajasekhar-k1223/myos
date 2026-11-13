# ELSEA OS – Sprint 7 Phase 1: Engineering Report 03
# Device Registry Specification (devmgr64)

## 1. Registry Data Structures & Global Limits

The device registry is defined in `src/arch/x86_64/devmgr/devmgr64.h` with the following compile-time limits:
- `DEVMGR_MAX_DEVICES`: 128 devices
- `DEVMGR_MAX_RESOURCES`: 256 resources
- `DEVMGR_MAX_DRIVERS`: 32 drivers
- `DEVMGR_MAX_DEV_RES`: 16 resources per single device

### 1.1 In-Kernel Device Node (`device_node_t`)

```c
typedef struct device_node {
    uint32_t        id;                  /* Monotonic unique kernel device ID (1..128) */
    uint32_t        parent_id;           /* Parent device ID (0 for root0) */
    char            name[32];            /* Unique device identifier (e.g. "pci00:03.0") */
    char            description[64];     /* Human-readable hardware description */
    
    dev_bus_t       bus_type;            /* BUS_TYPE_ROOT, SYSTEM, PCI, USB, PLATFORM, VIRTUAL */
    dev_class_t     device_class;        /* DEV_CLASS_SYSTEM, DISPLAY, NETWORK, STORAGE, INPUT, etc. */
    dev_state_t     state;               /* 9-state lifecycle enumeration */
    
    /* Hardware bus locations */
    bool            has_pci;
    uint8_t         pci_bus;
    uint8_t         pci_slot;
    uint8_t         pci_func;
    uint16_t        vendor_id;
    uint16_t        device_id_code;
    uint8_t         subclass;
    uint8_t         prog_if;

    /* Bound driver reference */
    device_driver_t* driver;
    char            driver_name[32];
    bool            driver_bound;

    /* Resource associations */
    uint32_t        resource_indices[DEVMGR_MAX_DEV_RES];
    uint32_t        resource_count;

    /* Operational telemetry */
    uint32_t        error_code;
    char            diagnostic_msg[64];
    bool            in_use;
} device_node_t;
```

### 1.2 User-Facing ABI Device Structure (`dev_info_user_t`)

Exposed to user space via `sys_dev_get_info()` (Syscall 48):

```c
typedef struct {
    uint32_t id;
    uint32_t parent_id;
    char     name[32];
    char     description[64];
    uint32_t bus_type;
    uint32_t device_class;
    uint32_t state;
    bool     has_pci;
    uint8_t  pci_bus;
    uint8_t  pci_slot;
    uint8_t  pci_func;
    uint16_t vendor_id;
    uint16_t device_id;
    char     driver_name[32];
    bool     driver_bound;
    uint32_t resource_count;
    uint32_t error_code;
    char     diagnostic_msg[64];
} dev_info_user_t;
```

## 2. Bus Origins and Device Classes

### 2.1 Supported Hardware Bus Types (`dev_bus_t`)
- `BUS_TYPE_ROOT`: Core system root bus (node #1).
- `BUS_TYPE_SYSTEM`: Internal platform structures (ACPI root, MADT).
- `BUS_TYPE_PCI`: PCI / PCI Express peripheral component interconnect.
- `BUS_TYPE_USB`: Universal Serial Bus peripherals (keyboards, mice).
- `BUS_TYPE_PLATFORM`: Fixed firmware or platform memory mappings (GOP framebuffer, CPU cores).
- `BUS_TYPE_VIRTUAL`: Kernel virtual or loopback adapters.

### 2.2 Standard Device Classes (`dev_class_t`)
- `DEV_CLASS_SYSTEM`: CPU core, interrupt controller, ACPI root.
- `DEV_CLASS_BRIDGE`: Host bridge, PCI-to-PCI bridge, ISA bridge.
- `DEV_CLASS_DISPLAY`: Framebuffers, VGA controllers, accelerators.
- `DEV_CLASS_NETWORK`: Ethernet controllers, Wi-Fi adapters.
- `DEV_CLASS_STORAGE`: NVMe controllers, SATA AHCI controllers, ATA IDE.
- `DEV_CLASS_INPUT`: Keyboards, mice, touchscreens.
- `DEV_CLASS_SERIAL_BUS`: xHCI USB host controllers, I2C, SPI.
- `DEV_CLASS_MULTIMEDIA`: Audio controllers, codecs.
- `DEV_CLASS_OTHER`: Unclassified peripheral hardware.
