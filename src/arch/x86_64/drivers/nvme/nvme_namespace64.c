#include "nvme_namespace64.h"
#include "../serial64.h"
#include <string.h>

int nvme_identify_controller(nvme_queue_pair_t* admin_qp, nvme_id_controller_t* out_id) {
    if (!admin_qp || !out_id) {
        return -1;
    }

    dma_buffer_t id_dma;
    int rc = dma64_alloc(4096, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &id_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate DMA buffer for Identify Controller: rc=%d\n", rc);
        return rc;
    }

    nvme_sqe_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.opc = 0x06; /* Identify */
    cmd.nsid = 0;
    cmd.cdw10 = 0x01; /* CNS = 1: Identify Controller */
    cmd.prp1 = id_dma.physical_address;

    nvme_cqe_t cqe;
    rc = nvme_submit_sync(admin_qp, &cmd, &cqe, 2000);
    if (rc != 0) {
        serial64_printf("[NVME64] Identify Controller command failed: rc=%d\n", rc);
        dma64_free(&id_dma);
        return rc;
    }

    memcpy(out_id, id_dma.virtual_address, sizeof(nvme_id_controller_t));
    dma64_free(&id_dma);
    return 0;
}

int nvme_identify_namespace(nvme_queue_pair_t* admin_qp, uint32_t nsid, nvme_namespace_t* out_ns) {
    if (!admin_qp || !out_ns || nsid == 0) {
        return -1;
    }

    memset(out_ns, 0, sizeof(nvme_namespace_t));

    dma_buffer_t id_dma;
    int rc = dma64_alloc(4096, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &id_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate DMA buffer for Identify Namespace: rc=%d\n", rc);
        return rc;
    }

    nvme_sqe_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.opc = 0x06; /* Identify */
    cmd.nsid = nsid;
    cmd.cdw10 = 0x00; /* CNS = 0: Identify Namespace */
    cmd.prp1 = id_dma.physical_address;

    nvme_cqe_t cqe;
    rc = nvme_submit_sync(admin_qp, &cmd, &cqe, 2000);
    if (rc != 0) {
        serial64_printf("[NVME64] Identify Namespace %u command failed: rc=%d\n", nsid, rc);
        dma64_free(&id_dma);
        return rc;
    }

    nvme_id_namespace_t* id_ns = (nvme_id_namespace_t*)id_dma.virtual_address;
    out_ns->nsid = nsid;
    out_ns->block_count = id_ns->nsze;

    uint8_t flbas_idx = id_ns->flbas & 0x0F;
    uint8_t lbads = id_ns->lbaf[flbas_idx].lbads;
    out_ns->block_size = (lbads >= 9) ? (1U << lbads) : 512;
    out_ns->capacity_bytes = out_ns->block_count * out_ns->block_size;
    out_ns->active = (out_ns->block_count > 0);

    dma64_free(&id_dma);
    return 0;
}
