#ifndef ELSEA_ARCH_X86_64_AHCI_DIAG64_H
#define ELSEA_ARCH_X86_64_AHCI_DIAG64_H

#include <stdint.h>
#include <stdbool.h>
#include "ahci_port64.h"
#include "ahci_identify64.h"

typedef struct {
    uint16_t vendor_id;
    uint16_t device_id;
    uint32_t ahci_version;
    uint32_t cap;
    uint32_t cap2;
    uint32_t pi;
    uint8_t  port_count;
    uint8_t  active_disk_count;
} ahci_diag_hba_info_t;

void ahci_diag_print_banner(const ahci_diag_hba_info_t* hba,
                            const ahci_port_t* ports,
                            const ahci_identify_info_t* id_infos,
                            uint8_t max_ports);

#endif /* ELSEA_ARCH_X86_64_AHCI_DIAG64_H */

