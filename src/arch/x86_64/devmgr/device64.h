#ifndef ELSEA_X86_64_DEVICE64_H
#define ELSEA_X86_64_DEVICE64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Hardware Bus Origins */
typedef enum {
    BUS_TYPE_ROOT = 0,
    BUS_TYPE_PLATFORM = 1,
    BUS_TYPE_PCI = 2,
    BUS_TYPE_PCIE = 3,
    BUS_TYPE_USB = 4,
    BUS_TYPE_ACPI = 5
} dev_bus_type_t;

/* Standard Hardware Classes */
typedef enum {
    DEV_CLASS_UNKNOWN = 0,
    DEV_CLASS_SYSTEM = 1,
    DEV_CLASS_PROCESSOR = 2,
    DEV_CLASS_BRIDGE = 3,
    DEV_CLASS_STORAGE = 4,
    DEV_CLASS_NETWORK = 5,
    DEV_CLASS_DISPLAY = 6,
    DEV_CLASS_MULTIMEDIA = 7,
    DEV_CLASS_INPUT = 8,
    DEV_CLASS_SERIAL_BUS = 9,
    DEV_CLASS_OTHER = 10
} dev_class_t;

/* Explicit Device Lifecycle States per Sprint 7 Phase 1 Specification */
typedef enum {
    DEV_STATE_NONE = 0,
    DEV_STATE_DISCOVERED = 1,
    DEV_STATE_IDENTIFIED = 2,
    DEV_STATE_RESOURCES_ASSIGNED = 3,
    DEV_STATE_DRIVER_MATCHED = 4,
    DEV_STATE_INITIALIZING = 5,
    DEV_STATE_ACTIVE = 6,
    DEV_STATE_DEGRADED = 7,
    DEV_STATE_FAILED = 8,
    DEV_STATE_STOPPED = 9
} dev_state_t;

/* String representation helpers */
static inline const char* devmgr64_bus_to_string(dev_bus_type_t bus) {
    switch (bus) {
        case BUS_TYPE_ROOT:     return "ROOT";
        case BUS_TYPE_PLATFORM: return "PLATFORM";
        case BUS_TYPE_PCI:      return "PCI";
        case BUS_TYPE_PCIE:     return "PCIE";
        case BUS_TYPE_USB:      return "USB";
        case BUS_TYPE_ACPI:     return "ACPI";
        default:                return "UNKNOWN";
    }
}

static inline const char* devmgr64_class_to_string(dev_class_t cls) {
    switch (cls) {
        case DEV_CLASS_SYSTEM:      return "System";
        case DEV_CLASS_PROCESSOR:   return "Processor";
        case DEV_CLASS_BRIDGE:      return "Bridge";
        case DEV_CLASS_STORAGE:     return "Storage";
        case DEV_CLASS_NETWORK:     return "Network";
        case DEV_CLASS_DISPLAY:     return "Display";
        case DEV_CLASS_MULTIMEDIA:  return "Multimedia";
        case DEV_CLASS_INPUT:       return "Input";
        case DEV_CLASS_SERIAL_BUS:  return "SerialBus";
        default:                    return "Other";
    }
}

static inline const char* devmgr64_state_to_string(dev_state_t st) {
    switch (st) {
        case DEV_STATE_DISCOVERED:          return "DISCOVERED";
        case DEV_STATE_IDENTIFIED:          return "IDENTIFIED";
        case DEV_STATE_RESOURCES_ASSIGNED:  return "RESOURCES_ASSIGNED";
        case DEV_STATE_DRIVER_MATCHED:      return "DRIVER_MATCHED";
        case DEV_STATE_INITIALIZING:        return "INITIALIZING";
        case DEV_STATE_ACTIVE:              return "ACTIVE";
        case DEV_STATE_DEGRADED:            return "DEGRADED";
        case DEV_STATE_FAILED:              return "FAILED";
        case DEV_STATE_STOPPED:             return "STOPPED";
        default:                            return "UNKNOWN";
    }
}

/* Valid transition rule engine:
   DISCOVERED -> IDENTIFIED -> RESOURCES_ASSIGNED -> DRIVER_MATCHED -> INITIALIZING -> ACTIVE
   Any state -> FAILED
   ACTIVE -> DEGRADED, STOPPED
   DEGRADED -> ACTIVE, FAILED, STOPPED
   FAILED -> STOPPED, INITIALIZING (retry)
   STOPPED -> INITIALIZING (restart)
*/
static inline bool devmgr64_is_valid_transition(dev_state_t from, dev_state_t to) {
    if (from == to) return true;
    if (to == DEV_STATE_FAILED) return true; /* Any device can transition to FAILED on hardware/driver error */

    switch (from) {
        case DEV_STATE_NONE:
            return (to == DEV_STATE_DISCOVERED);

        case DEV_STATE_DISCOVERED:
            return (to == DEV_STATE_IDENTIFIED || to == DEV_STATE_STOPPED);

        case DEV_STATE_IDENTIFIED:
            return (to == DEV_STATE_RESOURCES_ASSIGNED || to == DEV_STATE_STOPPED);

        case DEV_STATE_RESOURCES_ASSIGNED:
            return (to == DEV_STATE_DRIVER_MATCHED || to == DEV_STATE_STOPPED);

        case DEV_STATE_DRIVER_MATCHED:
            return (to == DEV_STATE_INITIALIZING || to == DEV_STATE_STOPPED);

        case DEV_STATE_INITIALIZING:
            return (to == DEV_STATE_ACTIVE || to == DEV_STATE_DEGRADED || to == DEV_STATE_STOPPED);

        case DEV_STATE_ACTIVE:
            return (to == DEV_STATE_DEGRADED || to == DEV_STATE_STOPPED);

        case DEV_STATE_DEGRADED:
            return (to == DEV_STATE_ACTIVE || to == DEV_STATE_STOPPED);

        case DEV_STATE_FAILED:
            return (to == DEV_STATE_STOPPED || to == DEV_STATE_INITIALIZING);

        case DEV_STATE_STOPPED:
            return (to == DEV_STATE_INITIALIZING || to == DEV_STATE_DISCOVERED);

        default:
            return false;
    }
}

#endif /* ELSEA_X86_64_DEVICE64_H */
