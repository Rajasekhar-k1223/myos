#ifndef ELSEA_ARCH_X86_64_AHCI64_H
#define ELSEA_ARCH_X86_64_AHCI64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "shared/block/block_device.h"
#include "../../storage/partition64.h"
#include "ahci_port64.h"
#include "ahci_command64.h"
#include "ahci_dma64.h"
#include "ahci_identify64.h"
#include "ahci_block64.h"
#include "ahci_diag64.h"

#define AHCI_MAX_PORTS   32
#define AHCI_MAX_DISKS   8

typedef struct {
    bool                present;
    bool                initialized;
    uint16_t            pci_vendor;
    uint16_t            pci_device;
    uint8_t             pci_bus;
    uint8_t             pci_slot;
    uint8_t             pci_func;
    uint64_t            bar5_phys;
    uint64_t            bar5_virt;

    uint32_t            cap;
    uint32_t            ghc;
    uint32_t            is;
    uint32_t            pi;
    uint32_t            vs;
    uint32_t            cap2;
    uint32_t            bohc;

    ahci_port_t         ports[AHCI_MAX_PORTS];
    ahci_identify_info_t id_infos[AHCI_MAX_PORTS];
    uint8_t             active_disk_count;

    block_device_t      bdevs[AHCI_MAX_DISKS];
    ahci_block_priv_t   bdev_priv[AHCI_MAX_DISKS];
    partition64_table_t part_tables[AHCI_MAX_DISKS];
    bool                gpt_valid[AHCI_MAX_DISKS];
    bool                ext2_verified[AHCI_MAX_DISKS];
} ahci_controller_state_t;

int  ahci64_init(void);
void ahci64_print_diagnostics(void);
void ahci64_test(void);
const ahci_controller_state_t* ahci64_get_state(void);

#endif /* ELSEA_ARCH_X86_64_AHCI64_H */

