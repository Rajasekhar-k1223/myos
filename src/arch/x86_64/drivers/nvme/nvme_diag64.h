#ifndef ELSEA_ARCH_X86_64_NVME_DIAG64_H
#define ELSEA_ARCH_X86_64_NVME_DIAG64_H

#include <stdint.h>
#include <stdbool.h>
#include "nvme_namespace64.h"

void nvme_diag_print_controller(const nvme_id_controller_t* id, const nvme_namespace_t* ns,
                                uint16_t admin_q_depth, uint16_t io_q_depth);

#endif /* ELSEA_ARCH_X86_64_NVME_DIAG64_H */

