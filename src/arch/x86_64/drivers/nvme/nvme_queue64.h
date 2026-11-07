#ifndef ELSEA_ARCH_X86_64_NVME_QUEUE64_H
#define ELSEA_ARCH_X86_64_NVME_QUEUE64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../../memory/dma64.h"

#define NVME_DEFAULT_QUEUE_SIZE 64

/* NVMe SQE (64 bytes) */
typedef struct __attribute__((packed)) {
    uint8_t  opc;
    uint8_t  fuse;
    uint16_t cid;
    uint32_t nsid;
    uint64_t reserved1;
    uint64_t mptr;
    uint64_t prp1;
    uint64_t prp2;
    uint32_t cdw10;
    uint32_t cdw11;
    uint32_t cdw12;
    uint32_t cdw13;
    uint32_t cdw14;
    uint32_t cdw15;
} nvme_sqe_t;

/* NVMe CQE (16 bytes) */
typedef struct __attribute__((packed)) {
    uint32_t dw0;
    uint32_t dw1;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t cid;
    uint16_t status;
} nvme_cqe_t;

/* Status field decoding */
#define NVME_CQE_PHASE(s)       ((s) & 0x01)
#define NVME_CQE_STATUS_CODE(s) (((s) >> 1) & 0xFF)
#define NVME_CQE_SCT(s)         (((s) >> 9) & 0x07)
#define NVME_CQE_MORE(s)        (((s) >> 14) & 0x01)
#define NVME_CQE_DNR(s)         (((s) >> 15) & 0x01)

typedef struct {
    uint16_t       qid;
    uint16_t       size;
    uint16_t       sq_tail;
    uint16_t       cq_head;
    uint8_t        cq_phase;
    uint16_t       next_cid;
    volatile uint32_t* sq_doorbell;
    volatile uint32_t* cq_doorbell;
    dma_buffer_t   sq_dma;
    dma_buffer_t   cq_dma;
    volatile nvme_sqe_t* sq;
    volatile nvme_cqe_t* cq;
} nvme_queue_pair_t;

int  nvme_queue_init(nvme_queue_pair_t* qp, uint16_t qid, uint16_t size,
                     volatile uint32_t* sq_db, volatile uint32_t* cq_db);
void nvme_queue_free(nvme_queue_pair_t* qp);
int  nvme_submit_sync(nvme_queue_pair_t* qp, nvme_sqe_t* cmd, nvme_cqe_t* out_cqe, uint32_t timeout_ms);

#endif /* ELSEA_ARCH_X86_64_NVME_QUEUE64_H */

