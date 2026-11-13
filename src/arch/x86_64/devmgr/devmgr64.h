#ifndef ELSEA_X86_64_DEVMGR64_H
#define ELSEA_X86_64_DEVMGR64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "device64.h"
#include "device_resource64.h"
#include "driver64.h"

#define DEVMGR_MAX_DEVICES   128
#define DEVMGR_MAX_RESOURCES 256
#define DEVMGR_MAX_DRIVERS   32
#define DEVMGR_MAX_DEV_RES   16

/* In-Kernel Device Node Representation */
typedef struct device_node {
    uint32_t            device_id;          /* 1-based unique kernel device ID */
    uint32_t            parent_id;          /* Parent device ID (0 for root) */
    char                name[48];           /* Identifier, e.g. "pci0:03.0", "cpu0" */
    char                description[64];    /* e.g. "Intel 82540EM Gigabit Ethernet" */
    dev_bus_type_t      bus_type;           /* Bus origin */
    dev_class_t         device_class;       /* Hardware class */
    uint8_t             subclass;           /* Subclass */
    uint8_t             prog_if;            /* Programming Interface */
    uint16_t            vendor_id;          /* Vendor ID (0 if not applicable) */
    uint16_t            device_id_code;     /* Device ID (0 if not applicable) */
    bool                has_pci;            /* True if physical PCI device */
    uint8_t             pci_bus;
    uint8_t             pci_slot;
    uint8_t             pci_func;
    char                acpi_hid[16];       /* ACPI Hardware ID if present */
    dev_state_t         state;              /* Current lifecycle state */

    /* Driver Binding */
    char                driver_name[32];    /* Bound driver name or "UNBOUND" */
    bool                driver_bound;       /* True if driver is attached */
    device_driver_t*    driver;             /* Pointer to bound driver */
    void*               driver_data;        /* Driver-specific private context */

    /* Resources */
    uint32_t            resource_indices[DEVMGR_MAX_DEV_RES];
    uint32_t            resource_count;

    /* Diagnostics and Health */
    char                diagnostic_msg[64]; /* Health message */
    uint32_t            error_code;         /* 0 if healthy */
    bool                in_use;             /* Registry slot allocation flag */
} device_node_t;

/* User-Space ABI Structures (Returned by sys_dev_get_info / sys_dev_get_resrc) */
typedef struct {
    uint32_t device_id;
    uint32_t parent_id;
    char     name[48];
    char     description[64];
    uint32_t bus_type;
    uint32_t device_class;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint16_t vendor_id;
    uint16_t device_id_code;
    uint8_t  has_pci;
    uint8_t  pci_bus;
    uint8_t  pci_slot;
    uint8_t  pci_func;
    char     acpi_hid[16];
    uint32_t state;
    char     driver_name[32];
    uint32_t driver_bound;
    uint32_t resource_count;
    char     diagnostic_msg[64];
    uint32_t error_code;
} dev_info_user_t;

typedef struct {
    uint32_t resource_id;
    uint32_t owner_dev_id;
    uint32_t type;
    char     name[32];
    uint64_t base;
    uint64_t length;
    uint64_t virt_addr;
    uint32_t extra1; /* Vector, alignment, or cache policy */
    uint32_t extra2; /* GSI, trigger/polarity, or BAR index */
    uint32_t is_allocated;
} dev_res_user_t;

/* Kernel Subsystem Interfaces */
int              devmgr64_init(void);
int              devmgr64_register_device(const device_node_t* dev, uint32_t* out_id);
device_node_t*   devmgr64_get_device(uint32_t device_id);
device_node_t*   devmgr64_find_by_pci(uint8_t bus, uint8_t slot, uint8_t func);
device_node_t*   devmgr64_find_by_name(const char* name);
uint32_t         devmgr64_get_device_count(void);

int              devmgr64_register_driver(device_driver_t* drv);
int              devmgr64_match_and_bind(uint32_t device_id);
int              devmgr64_set_state(uint32_t device_id, dev_state_t new_state);

int              devmgr64_add_resource(uint32_t device_id, const device_resource_t* res, uint32_t* out_res_id);
int              devmgr64_release_resource(uint32_t res_id);
device_resource_t* devmgr64_get_resource(uint32_t res_id);

void             devmgr64_populate_from_system(void);
void             devmgr64_print_inventory(void);
void             devmgr64_test(void);

#endif /* ELSEA_X86_64_DEVMGR64_H */
