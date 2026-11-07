#include "dma64.h"
#include "pmm64.h"
#include "vmm64.h"
#include "../drivers/serial64.h"
#include <string.h>

static dma64_stats_t s_dma_stats;

int dma64_init(void) {
    memset(&s_dma_stats, 0, sizeof(s_dma_stats));
    serial64_print("[DMA64] Native DMA memory allocator initialized.\n");
    return 0;
}

int dma64_alloc(uint64_t size, uint64_t alignment, uint64_t max_physical_address, uint32_t flags, dma_buffer_t* out) {
    if (!out || size == 0) {
        s_dma_stats.allocation_failures++;
        return -1;
    }

    /* Arithmetic overflow checks */
    if (size > (1ULL << 36)) {
        s_dma_stats.allocation_failures++;
        return -1;
    }

    if (alignment == 0) {
        alignment = 64; /* Default xHCI descriptor alignment */
    }

    if ((flags & DMA_FLAG_32BIT) && (max_physical_address == 0 || max_physical_address > DMA_MAX_32BIT_ADDR)) {
        max_physical_address = DMA_MAX_32BIT_ADDR;
    }

    uint64_t pages = (size + 4095ULL) / 4096ULL;

    uint64_t phys = pmm64_alloc_frames_aligned(pages, alignment, max_physical_address);
    if (phys == 0) {
        s_dma_stats.allocation_failures++;
        serial64_printf("[DMA64] ERROR: Out of contiguous physical frames (pages: %d, align: 0x%x, max: 0x%x)\n",
                        pages, alignment, max_physical_address);
        return -2;
    }

    /* Physical addresses below 4 GiB are identity-mapped in ELSEA OS */
    void* virt = (void*)phys;

    if (flags & DMA_FLAG_ZERO) {
        memset(virt, 0, pages * 4096ULL);
    }

    out->virtual_address  = virt;
    out->physical_address = phys;
    out->size             = size;
    out->alignment        = alignment;
    out->flags            = flags;
    out->page_count       = pages;

    s_dma_stats.active_buffers++;
    s_dma_stats.active_bytes += (pages * 4096ULL);
    s_dma_stats.total_allocations++;

    return 0;
}

int dma64_free(dma_buffer_t* buffer) {
    if (!buffer || buffer->physical_address == 0 || buffer->page_count == 0) {
        return -1;
    }

    pmm64_free_frames(buffer->physical_address, buffer->page_count);

    if (s_dma_stats.active_buffers > 0) s_dma_stats.active_buffers--;
    if (s_dma_stats.active_bytes >= (buffer->page_count * 4096ULL)) {
        s_dma_stats.active_bytes -= (buffer->page_count * 4096ULL);
    }
    s_dma_stats.total_frees++;

    memset(buffer, 0, sizeof(*buffer));
    return 0;
}

void dma64_get_stats(dma64_stats_t* out) {
    if (out) *out = s_dma_stats;
}

void dma64_test(void) {
    serial64_print("[TEST-DMA] Running Native DMA Memory Verification Suite...\n");

    /* Test 1: Standard 4KB buffer allocation */
    dma_buffer_t b1;
    int r1 = dma64_alloc(4096, 4096, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO | DMA_FLAG_32BIT, &b1);
    if (r1 == 0 && b1.physical_address != 0 && (b1.physical_address % 4096 == 0) && b1.physical_address <= DMA_MAX_32BIT_ADDR) {
        serial64_printf("[TEST-DMA 1] PASS: 4KB DMA buffer allocated (Phys: 0x%x, Virt: 0x%x)\n",
                        b1.physical_address, b1.virtual_address);
    } else {
        serial64_print("[TEST-DMA 1] FAIL: 4KB DMA allocation failed\n");
    }

    /* Test 2: High alignment (64 KiB alignment for rings) */
    dma_buffer_t b2;
    int r2 = dma64_alloc(8192, 65536, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO, &b2);
    if (r2 == 0 && (b2.physical_address % 65536 == 0)) {
        serial64_printf("[TEST-DMA 2] PASS: 64KB-aligned buffer allocated (Phys: 0x%x, Align: 0x%x)\n",
                        b2.physical_address, b2.alignment);
    } else {
        serial64_printf("[TEST-DMA 2] FAIL: Alignment not satisfied (Phys: 0x%x)\n", b2.physical_address);
    }

    /* Test 3: Zero-initialization integrity */
    bool zero_ok = true;
    uint8_t* ptr = (uint8_t*)b1.virtual_address;
    for (int i = 0; i < 4096; i++) {
        if (ptr[i] != 0) { zero_ok = false; break; }
    }
    if (zero_ok) {
        serial64_print("[TEST-DMA 3] PASS: DMA buffer zero-initialization verified\n");
    } else {
        serial64_print("[TEST-DMA 3] FAIL: DMA buffer contains non-zero data\n");
    }

    /* Test 4: Rejection of zero size */
    dma_buffer_t b_err;
    int r4 = dma64_alloc(0, 4096, 0, 0, &b_err);
    if (r4 != 0) {
        serial64_print("[TEST-DMA 4] PASS: Correctly rejected zero-size allocation request\n");
    } else {
        serial64_print("[TEST-DMA 4] FAIL: Accepted zero size\n");
    }

    /* Test 5: Clean deallocation */
    int f1 = dma64_free(&b1);
    int f2 = dma64_free(&b2);
    if (f1 == 0 && f2 == 0 && s_dma_stats.active_buffers == 0) {
        serial64_print("[TEST-DMA 5] PASS: Controlled release of DMA buffers (0 active buffers remaining)\n");
    } else {
        serial64_print("[TEST-DMA 5] FAIL: Deallocation failed or active buffer leak\n");
    }

    serial64_print("[TEST-DMA] Verification Complete.\n");
}

