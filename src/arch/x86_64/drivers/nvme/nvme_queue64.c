#include "nvme_queue64.h"
#include "../serial64.h"
#include <string.h>

int nvme_queue_init(nvme_queue_pair_t* qp, uint16_t qid, uint16_t size,
                    volatile uint32_t* sq_db, volatile uint32_t* cq_db) {
    if (!qp || size == 0 || !sq_db || !cq_db) {
        return -1;
    }

    memset(qp, 0, sizeof(nvme_queue_pair_t));
    qp->qid = qid;
    qp->size = size;
    qp->sq_tail = 0;
    qp->cq_head = 0;
    qp->cq_phase = 1;
    qp->next_cid = 1;
    qp->sq_doorbell = sq_db;
    qp->cq_doorbell = cq_db;

    size_t sq_bytes = (size_t)size * sizeof(nvme_sqe_t);
    size_t cq_bytes = (size_t)size * sizeof(nvme_cqe_t);

    int rc = dma64_alloc(sq_bytes, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &qp->sq_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate SQ DMA buffer for QID %u: rc=%d\n", qid, rc);
        return rc;
    }

    rc = dma64_alloc(cq_bytes, 4096, DMA_MAX_64BIT_ADDR, DMA_FLAG_ZERO, &qp->cq_dma);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate CQ DMA buffer for QID %u: rc=%d\n", qid, rc);
        dma64_free(&qp->sq_dma);
        return rc;
    }

    qp->sq = (volatile nvme_sqe_t*)qp->sq_dma.virtual_address;
    qp->cq = (volatile nvme_cqe_t*)qp->cq_dma.virtual_address;

    return 0;
}

void nvme_queue_free(nvme_queue_pair_t* qp) {
    if (!qp) {
        return;
    }
    if (qp->sq_dma.virtual_address) {
        dma64_free(&qp->sq_dma);
    }
    if (qp->cq_dma.virtual_address) {
        dma64_free(&qp->cq_dma);
    }
    memset(qp, 0, sizeof(nvme_queue_pair_t));
}

int nvme_submit_sync(nvme_queue_pair_t* qp, nvme_sqe_t* cmd, nvme_cqe_t* out_cqe, uint32_t timeout_ms) {
    if (!qp || !cmd) {
        return -1;
    }

    cmd->cid = qp->next_cid++;
    if (qp->next_cid == 0) {
        qp->next_cid = 1;
    }

    uint16_t tail = qp->sq_tail;
    qp->sq[tail] = *cmd;

    qp->sq_tail = (tail + 1) % qp->size;

    asm volatile("mfence" ::: "memory");
    *qp->sq_doorbell = qp->sq_tail;

    /* Poll for completion */
    uint32_t max_polls = (timeout_ms == 0) ? 5000000 : (timeout_ms * 10000);
    for (uint32_t poll = 0; poll < max_polls; poll++) {
        volatile nvme_cqe_t* cqe = &qp->cq[qp->cq_head];
        uint16_t status = cqe->status;
        uint8_t phase = NVME_CQE_PHASE(status);

        if (phase == qp->cq_phase) {
            /* Completed */
            if (out_cqe) {
                *out_cqe = *cqe;
            }

            uint16_t cqe_cid = cqe->cid;
            qp->cq_head = (qp->cq_head + 1) % qp->size;
            if (qp->cq_head == 0) {
                qp->cq_phase ^= 1;
            }

            asm volatile("mfence" ::: "memory");
            *qp->cq_doorbell = qp->cq_head;

            uint8_t sc = NVME_CQE_STATUS_CODE(status);
            uint8_t sct = NVME_CQE_SCT(status);
            if (sc != 0 || sct != 0) {
                serial64_printf("[NVME64] Cmd CID %u (expected %u) failed with status 0x%x (SCT=%u SC=%u)\n",
                                (uint64_t)cqe_cid, (uint64_t)cmd->cid, (uint64_t)status, (uint64_t)sct, (uint64_t)sc);
                return -2;
            }
            return 0;
        }

        for (volatile int d = 0; d < 100; d++) {
            asm volatile("pause");
        }
    }

    serial64_printf("[NVME64] Timeout waiting for command CID %u on QID %u\n", cmd->cid, qp->qid);
    return -3;
}
