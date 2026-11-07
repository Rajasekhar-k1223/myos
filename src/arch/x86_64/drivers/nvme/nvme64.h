#ifndef ELSEA_ARCH_X86_64_NVME64_H
#define ELSEA_ARCH_X86_64_NVME64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "shared/block/block_device.h"
#include "nvme_prp64.h"
#include "nvme_queue64.h"
#include "nvme_namespace64.h"
#include "nvme_block64.h"
#include "nvme_diag64.h"
#include "../../storage/partition64.h"

typedef struct {
    bool                present;
    bool                initialized;
    uint16_t            pci_vendor;
    uint16_t            pci_device;
    uint8_t             pci_bus;
    uint8_t             pci_slot;
    uint8_t             pci_func;
    uint64_t            bar0_phys;
    uint64_t            bar0_virt;
    uint32_t            doorbell_stride;
    uint32_t            timeout_ms;
    uint16_t            mqes;
    nvme_queue_pair_t   admin_qp;
    nvme_queue_pair_t   io_qp;
    nvme_id_controller_t id_ctrl;
    nvme_namespace_t    ns;
    block_device_t      bdev;
    partition64_table_t gpt_table;
    bool                gpt_valid;
    bool                ext2_verified;
} nvme_controller_state_t;

int  nvme64_init(void);
void nvme64_print_diagnostics(void);
void nvme64_test(void);
const nvme_controller_state_t* nvme64_get_state(void);

#endif /* ELSEA_ARCH_X86_64_NVME64_H */

