#ifndef PMM_H
#define PMM_H

#include <stdint.h>

#define PMM_FRAME_SIZE  4096u
/* 1,048,576 frames cover the complete 32-bit physical address space (4 GiB). */
#define PMM_MAX_FRAMES  1048576u

/* Initialise from the entry area of a validated Multiboot2 mmap tag.
 * entry_size is the Multiboot2 entry stride; total_bytes excludes its header. */
void     pmm_init(uint32_t mmap_tag_addr, uint32_t entry_size, uint32_t total_bytes);

/* Reserve a physical byte range. The range is rounded outward to full pages. */
void     pmm_mark_used(uint32_t start, uint32_t size);

/* Allocate/free one 4 KiB physical frame. Allocation returns 0 on exhaustion.
 * Free ignores unaligned, out-of-range, reserved, and already-freed addresses. */
void*    pmm_alloc_frame(void);
/* Allocate frame_count adjacent physical frames below the 3 GiB direct-map
 * ceiling; returns 0 on failure. */
void*    pmm_alloc_contiguous(uint32_t frame_count);
void     pmm_free_frame(void* addr);

/* Returns nonzero when frame allocation/free invariants pass. */
int      pmm_self_test(void);
uint32_t pmm_get_used_frames(void);
uint32_t pmm_get_max_frames(void);

#endif
