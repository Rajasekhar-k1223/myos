# ELSEA OS – Sprint 7 Phase 0: Unified Device Manager Architecture Proposal

## 1. Problem Statement: Current Ad-Hoc Driver Model

In the current kernel architecture, device driver discovery and initialization are hardcoded and decentralized:
- `kmain64()` explicitly invokes `xhci64_init()`, `nvme64_init()`, `ahci64_init()`, and `e1000_init()`.
- Each driver scans the raw PCI inventory array independently, hardcoding its own matching logic.
- There is no centralized tracking of claimed MMIO ranges, assigned IRQ vectors, or DMA allocations.
- There is no standardized driver lifecycle (Probe, Attach, Detach, Suspend, Resume).
- There is no unified user-space hardware enumeration interface (such as `/sys/devices` or a native hardware inspection utility).

## 2. Proposed Architecture: Native Device Manager (`devmgr64`)

To unify all platform hardware under a structured, secure, and extensible subsystem, a native **Device Manager** is proposed for Sprint 7.

### A. Core Architectural Components

```mermaid
flowchart TD
    subgraph UserSpace["User-Space Applications"]
        CLI["hwinfo64 / devmgr CLI"]
        GUI["Device Manager Applet (LVGL)"]
    end

    subgraph Syscall["Kernel Syscall Layer"]
        SYS_DEV["sys_dev_get_tree()<br/>sys_dev_get_info()<br/>sys_dev_control()"]
    end

    subgraph Core["Device Manager Core (devmgr64.c)"]
        TREE["Unified Device Tree<br/>(Bus -> Controller -> Device -> Function)"]
        REGISTRY["Driver Registry & Match Engine<br/>(PCI IDs, Class Codes, ACPI HIDs)"]
        RES["Resource Arbitrator<br/>(MMIO Tracking, IRQ Allocation, DMA Bounds)"]
        EVENT["Device Event Dispatcher<br/>(Attach, Detach, Error, Power)"]
    end

    subgraph Buses["Bus Enumerators"]
        BUS_PCI["PCI/PCIe Bus Enumerator"]
        BUS_ACPI["ACPI Namespace Enumerator"]
        BUS_USB["USB Hub / xHCI Enumerator"]
    end

    subgraph Drivers["Registered Device Drivers"]
        DRV_NET["e1000 NIC Driver"]
        DRV_NVME["NVMe Storage Driver"]
        DRV_AHCI["AHCI SATA Driver"]
        DRV_XHCI["USB xHCI Controller Driver"]
        DRV_HID["USB HID Keyboard/Mouse"]
        DRV_HDA["Intel HDA Audio Driver (Proposed)"]
    end

    CLI & GUI --> SYS_DEV
    SYS_DEV --> TREE
    TREE --> REGISTRY & RES & EVENT
    REGISTRY --> BUS_PCI & BUS_ACPI & BUS_USB
    BUS_PCI --> DRV_NET & DRV_NVME & DRV_AHCI & DRV_XHCI & DRV_HDA
    BUS_USB --> DRV_HID
```

### B. Device Identity & Driver Structure

```c
typedef enum {
    DEV_BUS_ROOT,
    DEV_BUS_PCI,
    DEV_BUS_PCIE,
    DEV_BUS_USB,
    DEV_BUS_ACPI,
    DEV_BUS_PLATFORM
} dev_bus_type_t;

typedef enum {
    DEV_CLASS_UNKNOWN,
    DEV_CLASS_SYSTEM,
    DEV_CLASS_BRIDGE,
    DEV_CLASS_STORAGE,
    DEV_CLASS_NETWORK,
    DEV_CLASS_DISPLAY,
    DEV_CLASS_MULTIMEDIA,
    DEV_CLASS_INPUT,
    DEV_CLASS_SERIAL_BUS
} dev_class_t;

typedef enum {
    DEV_STATE_UNATTACHED,
    DEV_STATE_ATTACHED,
    DEV_STATE_RUNNING,
    DEV_STATE_SUSPENDED,
    DEV_STATE_ERROR,
    DEV_STATE_REMOVED
} dev_state_t;

typedef struct device_node {
    uint32_t            device_id;          /* Global unique device index */
    char                name[64];           /* Human-readable name */
    dev_bus_type_t      bus_type;           /* Bus origin */
    dev_class_t         device_class;       /* Standard hardware class */
    dev_state_t         state;              /* Current driver state */

    /* Hardware Identifiers */
    uint16_t            vendor_id;
    uint16_t            device_id_code;
    uint8_t             class_code;
    uint8_t             subclass_code;
    uint8_t             prog_if;
    char                acpi_hid[16];

    /* Resource Allocations */
    uint64_t            mmio_base;
    uint64_t            mmio_size;
    uint8_t             irq_vector;
    uint8_t             ioapic_gsi;
    uint32_t            dma_buffers_active;

    /* Topology */
    struct device_node* parent;
    struct device_node* first_child;
    struct device_node* next_sibling;

    /* Attached Driver */
    struct device_driver* driver;
    void*                 driver_private;
} device_node_t;

typedef struct device_driver {
    const char*         name;
    dev_class_t         target_class;
    
    /* Probe: Return score > 0 if hardware is supported */
    int  (*probe)(device_node_t* dev);
    /* Attach: Map resources and initialize hardware */
    int  (*attach)(device_node_t* dev);
    /* Detach: Shutdown hardware and release resources */
    int  (*detach)(device_node_t* dev);
    /* Suspend / Resume: Power management */
    int  (*suspend)(device_node_t* dev, int power_state);
    int  (*resume)(device_node_t* dev);
} device_driver_t;
```

## 3. Backward Compatibility & Non-Disruptive Migration

To prevent breaking existing working drivers (e1000, NVMe, AHCI, xHCI):
1. **Preservation of Driver Logic**: Existing drivers retain their internal logic, register maps, and operational rings intact.
2. **Registration Wrapper**: Drivers will implement a lightweight `driver_register()` wrapper supplying `probe` and `attach` function pointers.
3. **No Flag Days**: The device tree will initially be populated during bus enumeration, allowing legacy init calls to query the tree without modifying driver internals.
