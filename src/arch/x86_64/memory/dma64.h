#ifndef ELSEA_X86_64_DMA64_H
#define ELSEA_X86_64_DMA64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DMA_FLAG_NONE         0
#define DMA_FLAG_ZERO         (1 << 0)
#define DMA_FLAG_32BIT        (1 << 1)
#define DMA_FLAG_UNCACHEABLE  (1 << 2)

#define DMA_MAX_32BIT_ADDR    0xFFFFFFFFULL
#define DMA_MAX_64BIT_ADDR    0xFFFFFFFFFFFFFFFFULL

typedef struct {
    void*    virtual_address;
    uint64_t physical_address;
    uint64_t size;
    uint64_t alignment;
    uint32_t flags;
    uint64_t page_count;
} dma_buffer_t;

typedef struct {
    uint32_t active_buffers;
    uint64_t active_bytes;
    uint32_t total_allocations;
    uint32_t total_frees;
    uint32_t allocation_failures;
} dma64_stats_t;

int  dma64_init(void);
int  dma64_alloc(uint64_t size, uint64_t alignment, uint64_t max_physical_address, uint32_t flags, dma_buffer_t* out);
int  dma64_free(dma_buffer_t* buffer);
void dma64_get_stats(dma64_stats_t* out);
void dma64_test(void);

#endif /* ELSEA_X86_64_DMA64_H */

