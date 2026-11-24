#ifndef ELSEA_X86_64_PCI64_H
#define ELSEA_X86_64_PCI64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define PCI64_MAX_DEVICES 128

/* PCI Base Address Register (BAR) */
typedef struct {
    uint64_t phys_base;
    uint64_t size_bytes;
    bool     is_io;
    bool     is_64bit;
    bool     is_prefetchable;
} pci64_bar_t;

/* Discovered PCI Device Structure */
typedef struct {
    uint16_t segment;
    uint8_t  bus;
    uint8_t  slot;
    uint8_t  func;

    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  revision_id;
    uint8_t  prog_if;
    uint8_t  subclass;
    uint8_t  class_code;
    uint8_t  header_type;
    bool     is_multifunction;

    /* Decoded BARs without register writing */
    pci64_bar_t bars[6];
    uint8_t  bar_count;

    /* Bridge information */
    uint8_t  primary_bus;
    uint8_t  secondary_bus;
    uint8_t  subordinate_bus;
} pci64_device_t;

/* Unified Hardware Inventory */
typedef struct {
    uint32_t total_devices;
    uint32_t bridges;
    uint32_t xhci_controllers;
    uint32_t nvme_controllers;
    uint32_t ahci_controllers;
    uint32_t display_controllers;
    uint32_t network_controllers;
    uint32_t audio_controllers;
    bool     ecam_active;
} pci64_inventory_t;

int      pci64_init(void);
int      pci64_enumerate(void);

uint32_t pci64_read_config_32(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset);
uint16_t pci64_read_config_16(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset);
uint8_t  pci64_read_config_8(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset);

void pci64_write_config_32(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint32_t val);
void pci64_write_config_16(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint16_t val);
void pci64_write_config_8(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint8_t val);

int  pci64_enable_bus_master(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func);

const pci64_inventory_t* pci64_get_inventory(void);
const pci64_device_t*    pci64_get_device(uint32_t index);
uint32_t                 pci64_get_device_count(void);

void pci64_test(void);

#endif /* ELSEA_X86_64_PCI64_H */
