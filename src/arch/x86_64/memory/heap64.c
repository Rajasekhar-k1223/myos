#include "heap64.h"
#include "pmm64.h"
#include "vmm64.h"
#include "arch/x86_64/drivers/serial64.h"

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096ULL
#endif

#define HEAP64_START_VIRT   0x0000000002000000ULL /* 32 MiB virtual address */
#define HEAP64_INITIAL_PAGES 256                  /* 1 MiB initial heap */
#define HEAP64_MAX_PAGES     4096                 /* 16 MiB max heap */
#define HEAP64_MAGIC         0x48454150           /* "HEAP" */

typedef struct heap_block {
    uint32_t magic;
    uint32_t is_free;
    size_t   size;               /* Usable bytes in block excluding header */
    struct heap_block* next;
    struct heap_block* prev;
} __attribute__((aligned(16))) heap_block_t;

static uint64_t s_heap_curr_top = HEAP64_START_VIRT;
static heap_block_t* s_first_block = NULL;
static size_t s_total_allocated = 0;
static size_t s_total_freed = 0;

static bool heap64_expand(size_t page_count) {
    for (size_t i = 0; i < page_count; i++) {
        uint64_t phys = pmm64_alloc_frame();
        if (!phys) {
            serial64_print("[HEAP64] Out of physical frames during heap expand!\n");
            return false;
        }
        vmm64_map_page(s_heap_curr_top, phys, VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE);
        s_heap_curr_top += PAGE_SIZE;
    }
    return true;
}

void heap64_init(void) {
    serial64_print("[HEAP64] Initializing 64-bit kernel heap...\n");
    if (!heap64_expand(HEAP64_INITIAL_PAGES)) {
        serial64_print("[HEAP64] FATAL: Failed to allocate initial heap pages!\n");
        return;
    }

    s_first_block = (heap_block_t*)HEAP64_START_VIRT;
    s_first_block->magic = HEAP64_MAGIC;
    s_first_block->is_free = 1;
    s_first_block->size = (HEAP64_INITIAL_PAGES * PAGE_SIZE) - sizeof(heap_block_t);
    s_first_block->next = NULL;
    s_first_block->prev = NULL;

    serial64_print("[HEAP64] Initialized 1 MiB heap at 0x");
    serial64_print_hex(HEAP64_START_VIRT);
    serial64_print("\n");
}

void* kmalloc64(size_t size) {
    if (size == 0) return NULL;

    /* Align size to 16 bytes */
    size = (size + 15) & ~15ULL;

    heap_block_t* curr = s_first_block;
    while (curr) {
        if (curr->magic != HEAP64_MAGIC) {
            serial64_print("[HEAP64] Heap corruption detected in kmalloc64!\n");
            return NULL;
        }

        if (curr->is_free && curr->size >= size) {
            /* Can we split this block? Need at least sizeof(heap_block_t) + 16 bytes */
            if (curr->size >= size + sizeof(heap_block_t) + 16) {
                heap_block_t* next_blk = (heap_block_t*)((uint8_t*)curr + sizeof(heap_block_t) + size);
                next_blk->magic = HEAP64_MAGIC;
                next_blk->is_free = 1;
                next_blk->size = curr->size - size - sizeof(heap_block_t);
                next_blk->next = curr->next;
                next_blk->prev = curr;

                if (curr->next) {
                    curr->next->prev = next_blk;
                }
                curr->next = next_blk;
                curr->size = size;
            }

            curr->is_free = 0;
            s_total_allocated += curr->size;
            return (void*)((uint8_t*)curr + sizeof(heap_block_t));
        }

        if (!curr->next) break;
        curr = curr->next;
    }

    /* Out of heap: attempt expansion */
    size_t needed_bytes = size + sizeof(heap_block_t);
    size_t needed_pages = (needed_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    if (needed_pages < 64) needed_pages = 64; /* Expand by at least 256KB */

    heap_block_t* new_blk = (heap_block_t*)s_heap_curr_top;
    if (!heap64_expand(needed_pages)) {
        return NULL;
    }

    new_blk->magic = HEAP64_MAGIC;
    new_blk->is_free = 1;
    new_blk->size = (needed_pages * PAGE_SIZE) - sizeof(heap_block_t);
    new_blk->next = NULL;
    new_blk->prev = curr;
    if (curr) curr->next = new_blk;

    /* Now allocate from new_blk */
    return kmalloc64(size);
}

void* kzalloc64(size_t size) {
    void* ptr = kmalloc64(size);
    if (ptr) {
        uint8_t* p = (uint8_t*)ptr;
        for (size_t i = 0; i < size; i++) p[i] = 0;
    }
    return ptr;
}

void kfree64(void* ptr) {
    if (!ptr) return;

    heap_block_t* blk = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (blk->magic != HEAP64_MAGIC) {
        serial64_print("[HEAP64] Invalid pointer passed to kfree64!\n");
        return;
    }

    blk->is_free = 1;
    s_total_freed += blk->size;

    /* Coalesce with next block if free */
    if (blk->next && blk->next->is_free) {
        blk->size += sizeof(heap_block_t) + blk->next->size;
        blk->next = blk->next->next;
        if (blk->next) {
            blk->next->prev = blk;
        }
    }

    /* Coalesce with prev block if free */
    if (blk->prev && blk->prev->is_free) {
        blk->prev->size += sizeof(heap_block_t) + blk->size;
        blk->prev->next = blk->next;
        if (blk->next) {
            blk->next->prev = blk->prev;
        }
    }
}

void heap64_dump_stats(void) {
    serial64_print("[HEAP64] Stats: Allocated: ");
    serial64_print_dec((uint64_t)s_total_allocated);
    serial64_print(" bytes, Freed: ");
    serial64_print_dec((uint64_t)s_total_freed);
    serial64_print(" bytes, Top: 0x");
    serial64_print_hex(s_heap_curr_top);
    serial64_print("\n");
}
