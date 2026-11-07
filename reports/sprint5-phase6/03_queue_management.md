# ELSEA OS Sprint 5 Phase 6: Queue Management & Doorbell Architecture

## 1. Submission Queue Entries (SQE)
- Size: Exactly 64 bytes (`sizeof(nvme_sqe_t) == 64`).
- Fields: `opc`, `fuse`, `cid`, `nsid`, `mptr`, `prp1`, `prp2`, `cdw10`..`cdw15`.

## 2. Completion Queue Entries (CQE)
- Size: Exactly 16 bytes (`sizeof(nvme_cqe_t) == 16`).
- Fields: `dw0`, `dw1`, `sq_head`, `sq_id`, `cid`, `status`.
- Phase Bit ($P$): Bit 0 of `status`. Inverts every time the Completion Queue pointer wraps around `size`.

## 3. Doorbell Registers
The doorbell offset for Queue $Q$ is computed dynamically from $DSTRD$:
$$\text{Offset}_{SQ}(Q) = 0x1000 + (2 \times Q) \times (4 \ll DSTRD)$$
$$\text{Offset}_{CQ}(Q) = 0x1000 + (2 \times Q + 1) \times (4 \ll DSTRD)$$

For Admin Queue ($Q = 0$):
- Admin SQ Tail Doorbell: `0x1000`
- Admin CQ Head Doorbell: `0x1004` (when $DSTRD = 0$)

For I/O Queue ($Q = 1$):
- I/O SQ 1 Tail Doorbell: `0x1008` (when $DSTRD = 0$)
- I/O CQ 1 Head Doorbell: `0x100C` (when $DSTRD = 0$)

## 4. Synchronous Execution Flow
1. Caller populates `nvme_sqe_t`.
2. Driver assigns sequential `cmd->cid` and writes SQE at `sq->tail`.
3. Advance `sq->tail = (sq->tail + 1) % sq->size`.
4. Issue `mfence` memory barrier and write `tail` to SQ Tail Doorbell.
5. Poll CQ head for `NVME_CQE_PHASE(cqe->status) == cq->phase`.
6. Advance `cq->head = (cq->head + 1) % cq->size`. Invert `cq->phase` on wrap.
7. Issue `mfence` memory barrier and write `head` to CQ Head Doorbell.
8. Verify Status Code (`NVME_CQE_STATUS_CODE(cqe->status) == 0`).
