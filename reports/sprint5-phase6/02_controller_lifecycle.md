# ELSEA OS Sprint 5 Phase 6: Controller Lifecycle & Reset Sequence

## 1. Capabilities Decoding
Prior to modifying controller registers, capabilities are inspected from `CAP`:
- `MQES` (bits 15:0): Maximum Queue Entries Supported (0-based).
- `TO` (bits 31:24): Timeout in 500 ms units. A minimum timeout of 1000 ms is guaranteed.
- `DSTRD` (bits 35:32): Doorbell Stride index $DSTRD$. Stride in bytes $= 4 \ll DSTRD$.

## 2. Reset Sequence
1. Check `CC.EN` (bit 0) and `CSTS.RDY` (bit 0).
2. If already active, clear `CC.EN = 0`.
3. Poll `CSTS.RDY` until it reads 0, with a bounded timeout loop derived from `CAP.TO`.

## 3. Enable Sequence
1. Allocate contiguous DMA physical memory for Admin Submission Queue (ASQ) and Admin Completion Queue (ACQ).
2. Write queue sizes into `AQA` register: `((ACQS - 1) << 16) | (ASQS - 1)`.
3. Program 64-bit physical addresses into `ASQ` and `ACQ` registers.
4. Program `CC` register:
   - `EN = 1` (bit 0)
   - `CSS = 0` (bits 6:4, NVM Command Set)
   - `MPS = 0` (bits 10:7, 4 KiB Host Memory Page Size)
   - `IOSQES = 6` (bits 19:16, $2^6 = 64$ bytes Submission Queue Entry Size)
   - `IOCQES = 4` (bits 23:20, $2^4 = 16$ bytes Completion Queue Entry Size)
5. Poll `CSTS.RDY` until it reads 1, bounded by `CAP.TO`.
