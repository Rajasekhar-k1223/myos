#ifndef ELSEA_X86_64_DRIVER64_H
#define ELSEA_X86_64_DRIVER64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "device64.h"

struct device_node;

typedef struct device_driver {
    char                name[32];           /* e.g. "e1000", "nvme", "ahci", "xhci" */
    char                version[16];        /* e.g. "1.0.0" */
    dev_class_t         target_class;       /* Target device class */
    uint32_t            flags;              /* Capability flags */

    /* Probe callback: return score > 0 if this driver can support the device */
    int  (*probe)(struct device_node* dev);

    /* Attach callback: bind and initialize hardware */
    int  (*attach)(struct device_node* dev);

    /* Optional shutdown/detach callback */
    int  (*detach)(struct device_node* dev);

    /* Optional health / diagnostic status callback: return 0 if healthy */
    int  (*health)(struct device_node* dev);

    /* Optional power management callbacks */
    int  (*suspend)(struct device_node* dev, int power_state);
    int  (*resume)(struct device_node* dev);
} device_driver_t;

#endif /* ELSEA_X86_64_DRIVER64_H */
