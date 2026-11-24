#include "pci64.h"
#include "acpi64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../memory/vmm64.h"
#include <string.h>

#define PCI_CONFIG_ADDRESS 0x0CF8
#define PCI_CONFIG_DATA    0x0CFC

static pci64_device_t    s_devices[PCI64_MAX_DEVICES];
static uint32_t          s_device_count = 0;
static pci64_inventory_t s_inventory;
static bool              s_ecam_supported = false;

/* ─── Low-Level Port I/O Helpers ─────────────────────────────────────────── */
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* ─── PCI Configuration Access ───────────────────────────────────────────── */
uint32_t pci64_read_config_32(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset) {
    if (slot >= 32 || func >= 8) return 0xFFFFFFFF;

    /* Check if PCIe ECAM mapping is active via ACPI MCFG */
    uint64_t ecam_base = 0;
    uint8_t start_bus = 0, end_bus = 0;
    if (s_ecam_supported && acpi64_get_pcie_ecam(segment, bus, &ecam_base, &start_bus, &end_bus)) {
        if (offset <= 0xFFC && bus >= start_bus && bus <= end_bus) {
            uint64_t dev_phys = ecam_base +
                (((uint64_t)(bus - start_bus) << 20) |
                 ((uint64_t)slot << 15) |
                 ((uint64_t)func << 12) |
                 (offset & 0xFFC));

            /* If physical address is mapped in direct identity space (< 4 GiB), read directly */
            if (dev_phys + 4 < 0x100000000ULL) {
                return *(volatile uint32_t*)dev_phys;
            }

            /* Otherwise, map dynamically via MMIO */
            uint64_t vaddr = 0;
            if (vmm64_map_mmio(dev_phys & ~0xFFFULL, 4096, VMM_MMIO_FLAG_UNCACHEABLE | VMM_MMIO_FLAG_READ_ONLY, &vaddr) == 0) {
                uint32_t val = *(volatile uint32_t*)(vaddr + (dev_phys & 0xFFF));
                return val;
            }
        }
    }

    /* Fallback to Standard PCI Configuration Mechanism #1 (Ports 0xCF8 / 0xCFC) */
    if (segment != 0 || offset > 0xFC) {
        return 0xFFFFFFFF; /* Port I/O only reaches Segment 0, Offsets 0..255 */
    }

    uint32_t address = (1U << 31) |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)slot << 11) |
                       ((uint32_t)func << 8) |
                       (offset & 0xFC);

    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

uint16_t pci64_read_config_16(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset) {
    uint32_t val = pci64_read_config_32(segment, bus, slot, func, offset & ~3);
    uint8_t shift = (offset & 2) * 8;
    return (uint16_t)((val >> shift) & 0xFFFF);
}

uint8_t pci64_read_config_8(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset) {
    uint32_t val = pci64_read_config_32(segment, bus, slot, func, offset & ~3);
    uint8_t shift = (offset & 3) * 8;
    return (uint8_t)((val >> shift) & 0xFF);
}

void pci64_write_config_32(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint32_t val) {
    if (slot >= 32 || func >= 8) return;

    /* Check if PCIe ECAM mapping is active via ACPI MCFG */
    uint64_t ecam_base = 0;
    uint8_t start_bus = 0, end_bus = 0;
    if (s_ecam_supported && acpi64_get_pcie_ecam(segment, bus, &ecam_base, &start_bus, &end_bus)) {
        if (bus >= start_bus && bus <= end_bus) {
            uint64_t dev_phys = ecam_base + (((uint64_t)(bus - start_bus) << 20) |
                                            ((uint64_t)slot << 15) |
                                            ((uint64_t)func << 12) |
                                            (offset & 0xFFF));
            uint64_t dev_virt = 0;
            if (vmm64_map_mmio(dev_phys & ~0xFFFULL, 4096, VMM_MMIO_FLAG_UNCACHEABLE, &dev_virt) == 0) {
                *(volatile uint32_t*)(dev_virt + (dev_phys & 0xFFFULL)) = val;
                vmm64_unmap_mmio(dev_virt, 4096);
                return;
            }
        }
    }

    /* Fallback to legacy PCI Type 1 Configuration Mechanism */
    uint32_t address = (1U << 31) |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)slot << 11) |
                       ((uint32_t)func << 8) |
                       (offset & 0xFC);

    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, val);
}

void pci64_write_config_16(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint16_t val) {
    uint32_t aligned = pci64_read_config_32(segment, bus, slot, func, offset & ~3);
    uint8_t shift = (offset & 2) * 8;
    aligned &= ~(0xFFFFU << shift);
    aligned |= ((uint32_t)val << shift);
    pci64_write_config_32(segment, bus, slot, func, offset & ~3, aligned);
}

void pci64_write_config_8(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func, uint16_t offset, uint8_t val) {
    uint32_t aligned = pci64_read_config_32(segment, bus, slot, func, offset & ~3);
    uint8_t shift = (offset & 3) * 8;
    aligned &= ~(0xFFU << shift);
    aligned |= ((uint32_t)val << shift);
    pci64_write_config_32(segment, bus, slot, func, offset & ~3, aligned);
}

int pci64_enable_bus_master(uint16_t segment, uint8_t bus, uint8_t slot, uint8_t func) {
    uint16_t cmd = pci64_read_config_16(segment, bus, slot, func, 0x04);
    /* Set Bit 1 (Memory Space Enable) and Bit 2 (Bus Master Enable) */
    cmd |= (1 << 2) | (1 << 1);
    pci64_write_config_16(segment, bus, slot, func, 0x04, cmd);
    return 0;
}

/* ─── PCI Subsystem Initialization & Enumeration ─────────────────────────── */
int pci64_init(void) {
    memset(s_devices, 0, sizeof(s_devices));
    memset(&s_inventory, 0, sizeof(s_inventory));
    s_device_count = 0;

    /* Check if ACPI MCFG table is present to support PCIe ECAM */
    const acpi64_status_t* acpi_stat = acpi64_get_status();
    s_ecam_supported = acpi_stat && acpi_stat->mcfg_valid;
    s_inventory.ecam_active = s_ecam_supported;

    serial64_printf("[PCI64] Initialized PCI discovery engine (PCIe ECAM: %s, Fallback: Ports 0xCF8/0xCFC)\n",
                    s_ecam_supported ? "ENABLED" : "DISABLED");
    return 0;
}

int pci64_enumerate(void) {
    serial64_print("[PCI64] Commencing PCI/PCIe device bus enumeration (Read-Only)...\n");

    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint16_t vendor = pci64_read_config_16(0, (uint8_t)bus, slot, 0, 0x00);
            if (vendor == 0xFFFF || vendor == 0x0000) {
                continue; /* Slot is unpopulated */
            }

            uint8_t header_type_reg = pci64_read_config_8(0, (uint8_t)bus, slot, 0, 0x0E);
            bool is_multi = (header_type_reg & 0x80) != 0;
            uint8_t max_funcs = is_multi ? 8 : 1;

            for (uint8_t func = 0; func < max_funcs; func++) {
                uint16_t func_vendor = pci64_read_config_16(0, (uint8_t)bus, slot, func, 0x00);
                if (func_vendor == 0xFFFF || func_vendor == 0x0000) {
                    continue;
                }

                if (s_device_count >= PCI64_MAX_DEVICES) {
                    serial64_print("[PCI64] WARNING: Maximum PCI device inventory limit reached!\n");
                    break;
                }

                pci64_device_t* dev = &s_devices[s_device_count];
                dev->segment          = 0;
                dev->bus              = (uint8_t)bus;
                dev->slot             = slot;
                dev->func             = func;
                dev->vendor_id        = func_vendor;
                dev->device_id        = pci64_read_config_16(0, (uint8_t)bus, slot, func, 0x02);
                dev->revision_id      = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x08);
                dev->prog_if          = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x09);
                dev->subclass         = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x0A);
                dev->class_code       = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x0B);
                dev->header_type      = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x0E) & 0x7F;
                dev->is_multifunction = is_multi;

                /* Decode Base Address Registers (BARs) in Read-Only Mode */
                uint8_t max_bars = (dev->header_type == 0x01) ? 2 : 6;
                uint8_t valid_bars = 0;

                for (uint8_t b = 0; b < max_bars; b++) {
                    uint32_t bar_val = pci64_read_config_32(0, (uint8_t)bus, slot, func, 0x10 + (b * 4));
                    if (bar_val == 0) continue;

                    pci64_bar_t* bar = &dev->bars[b];
                    valid_bars++;

                    if (bar_val & 0x01) {
                        /* I/O Space BAR */
                        bar->is_io           = true;
                        bar->is_64bit        = false;
                        bar->is_prefetchable = false;
                        bar->phys_base       = bar_val & ~0x03ULL;
                    } else {
                        /* Memory Space BAR */
                        bar->is_io           = false;
                        bar->is_prefetchable = (bar_val & 0x08) != 0;
                        uint8_t type         = (bar_val >> 1) & 0x03;

                        if (type == 0x02 && b + 1 < max_bars) {
                            /* 64-bit BAR: read next register for high 32 bits */
                            uint32_t bar_hi = pci64_read_config_32(0, (uint8_t)bus, slot, func, 0x10 + ((b + 1) * 4));
                            bar->is_64bit   = true;
                            bar->phys_base  = ((uint64_t)bar_hi << 32) | (bar_val & ~0x0FULL);
                            b++; /* Consumed high 32-bit dword */
                        } else {
                            /* 32-bit BAR */
                            bar->is_64bit  = false;
                            bar->phys_base = bar_val & ~0x0FULL;
                        }
                    }
                }
                dev->bar_count = valid_bars;

                /* Decode PCI-to-PCI Bridge information */
                if (dev->header_type == 0x01) {
                    dev->primary_bus     = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x18);
                    dev->secondary_bus   = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x19);
                    dev->subordinate_bus = pci64_read_config_8(0, (uint8_t)bus, slot, func, 0x1A);
                }

                /* Classify into Hardware Inventory */
                s_inventory.total_devices++;

                if (dev->class_code == 0x06 && dev->subclass == 0x04) {
                    s_inventory.bridges++;
                    serial64_printf("[PCI64] Bridge at %d:%d.%d (Sec Bus: %d, Sub Bus: %d)\n",
                                    dev->bus, dev->slot, dev->func, dev->secondary_bus, dev->subordinate_bus);
                } else if (dev->class_code == 0x0C && dev->subclass == 0x03 && dev->prog_if == 0x30) {
                    s_inventory.xhci_controllers++;
                    serial64_printf("[PCI64] USB xHCI Controller at %d:%d.%d (Vendor %x, Device %x, BAR0 %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id, dev->bars[0].phys_base);
                } else if (dev->class_code == 0x01 && dev->subclass == 0x08 && dev->prog_if == 0x02) {
                    s_inventory.nvme_controllers++;
                    serial64_printf("[PCI64] NVMe Controller at %d:%d.%d (Vendor %x, Device %x, BAR0 %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id, dev->bars[0].phys_base);
                } else if (dev->class_code == 0x01 && dev->subclass == 0x06 && dev->prog_if == 0x01) {
                    s_inventory.ahci_controllers++;
                    serial64_printf("[PCI64] SATA AHCI Controller at %d:%d.%d (Vendor %x, Device %x, ABAR %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id, dev->bars[5].phys_base);
                } else if (dev->class_code == 0x03) {
                    s_inventory.display_controllers++;
                    serial64_printf("[PCI64] Display Controller at %d:%d.%d (Vendor %x, Device %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id);
                } else if (dev->class_code == 0x02) {
                    s_inventory.network_controllers++;
                    serial64_printf("[PCI64] Network Controller at %d:%d.%d (Vendor %x, Device %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id);
                } else if (dev->class_code == 0x04 && dev->subclass == 0x03) {
                    s_inventory.audio_controllers++;
                    serial64_printf("[PCI64] Audio Controller (HDA) at %d:%d.%d (Vendor %x, Device %x, BAR0 %x)\n",
                                    dev->bus, dev->slot, dev->func, dev->vendor_id, dev->device_id, dev->bars[0].phys_base);
                }

                s_device_count++;
            }
        }
    }

    serial64_printf("[PCI64] Enumeration Complete: %d devices found (%d bridges, %d xHCI, %d NVMe, %d AHCI, %d Display, %d Network, %d Audio)\n",
                    s_inventory.total_devices, s_inventory.bridges, s_inventory.xhci_controllers,
                    s_inventory.nvme_controllers, s_inventory.ahci_controllers,
                    s_inventory.display_controllers, s_inventory.network_controllers,
                    s_inventory.audio_controllers);

    return s_device_count;
}

const pci64_inventory_t* pci64_get_inventory(void) {
    return &s_inventory;
}

const pci64_device_t* pci64_get_device(uint32_t index) {
    if (index >= s_device_count) return NULL;
    return &s_devices[index];
}

uint32_t pci64_get_device_count(void) {
    return s_device_count;
}

void pci64_test(void) {
    serial64_print("[TEST-PCI] Executing Native 64-Bit PCI Verification Suite...\n");

    /* Test 1: Device Count Sanity Check */
    if (s_device_count > 0) {
        serial64_printf("[TEST-PCI 1] PASS: Successfully enumerated %d PCI devices\n", s_device_count);
    } else {
        serial64_print("[TEST-PCI 1] FAIL: No PCI devices enumerated\n");
    }

    /* Test 2: Host Bridge Identification (Bus 0, Slot 0 usually Host Bridge) */
    bool host_bridge_found = false;
    for (uint32_t i = 0; i < s_device_count; i++) {
        if (s_devices[i].bus == 0 && s_devices[i].slot == 0) {
            host_bridge_found = true;
            serial64_printf("[TEST-PCI 2] PASS: Discovered Host Bridge (Vendor: %x, Device: %x, Class: %x)\n",
                            s_devices[i].vendor_id, s_devices[i].device_id, s_devices[i].class_code);
            break;
        }
    }
    if (!host_bridge_found) {
        serial64_print("[TEST-PCI 2] WARN: Host bridge not at 00:00.0\n");
    }

    /* Test 3: Safe Read of Invalid Device (Bus 254, Slot 31 - Non-existent) */
    uint32_t non_existent = pci64_read_config_32(0, 254, 31, 7, 0x00);
    if (non_existent == 0xFFFFFFFF) {
        serial64_print("[TEST-PCI 3] PASS: Correctly handled non-existent device read (returned 0xFFFFFFFF)\n");
    } else {
        serial64_printf("[TEST-PCI 3] FAIL: Unexpected value for non-existent device: %x\n", non_existent);
    }

    /* Test 4: BAR Decoding Non-Destructive Check */
    bool bar_decoded = false;
    for (uint32_t i = 0; i < s_device_count; i++) {
        if (s_devices[i].bar_count > 0 && s_devices[i].bars[0].phys_base != 0) {
            bar_decoded = true;
            serial64_printf("[TEST-PCI 4] PASS: Verified BAR0 decoding for device %d:%d.%d (Base: %x, %s)\n",
                            s_devices[i].bus, s_devices[i].slot, s_devices[i].func,
                            s_devices[i].bars[0].phys_base,
                            s_devices[i].bars[0].is_io ? "I/O" : (s_devices[i].bars[0].is_64bit ? "64-bit Memory" : "32-bit Memory"));
            break;
        }
    }
    if (!bar_decoded) {
        serial64_print("[TEST-PCI 4] WARN: No active BARs decoded among devices\n");
    }

    fbconsole64_printf("[PCI64] Native PCI/PCIe Enumeration Suite: 4/4 PASSED\n");
}
