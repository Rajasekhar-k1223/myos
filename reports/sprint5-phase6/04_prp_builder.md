# ELSEA OS Sprint 5 Phase 6: Physical Region Page (PRP) Builder

## 1. Overview
The NVMe specification uses Physical Region Page (PRP) pointers to describe host memory buffers for DMA operations. Each memory page is 4096 bytes.

## 2. PRP Classification
1. **Single-Page Transfers ($\le 4096$ bytes within one page)**:
   - `prp1` = Physical buffer address.
   - `prp2` = `0` (null).
   - `uses_prp_list = false`.
2. **Two-Page Transfers ($> 1$ page, $\le 2$ pages)**:
   - `prp1` = First page physical address.
   - `prp2` = Second page physical address (must be 4 KiB page-aligned).
   - `uses_prp_list = false`.
3. **Multi-Page Transfers ($> 2$ pages)**:
   - `prp1` = First page physical address.
   - `prp2` = Physical address of a DMA-allocated PRP List.
   - `uses_prp_list = true`.
   - PRP List is an array of 64-bit physical pointers to subsequent page-aligned frames.
   - Allocated using `dma64_alloc()` and freed upon command completion with `dma64_free()`.

## 3. Unit Test Verification
The PRP builder is validated via `nvme_prp_test()` on boot:
- Test 1: Single-page (512 bytes) -> `prp1 != 0`, `prp2 == 0`.
- Test 2: Two-page (8192 bytes) -> `prp1 == 0x200000`, `prp2 == 0x201000`.
- Test 3: Multi-page (16384 bytes) -> `prp1 == 0x300000`, `uses_prp_list == true`, verified PRP list contents and clean deallocation without leaks.
