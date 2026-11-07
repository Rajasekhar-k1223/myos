#ifndef ELSEA_ARCH_X86_64_AHCI_IDENTIFY64_H
#define ELSEA_ARCH_X86_64_AHCI_IDENTIFY64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "ahci_port64.h"

typedef struct {
    char     model[41];
    char     serial[21];
    char     firmware[9];
    uint64_t sector_count;
    uint32_t sector_size;
    uint64_t capacity_bytes;
    bool     lba48_supported;
} ahci_identify_info_t;

int ahci_identify_device(ahci_port_t* port, ahci_identify_info_t* out_info);

#endif /* ELSEA_ARCH_X86_64_AHCI_IDENTIFY64_H */

