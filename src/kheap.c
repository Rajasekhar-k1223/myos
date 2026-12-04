#include "kheap.h"
#include "pmm.h"
#include "string.h"

/*
 * Best-fit free list heap with forward+backward coalescing.
 * 8-byte aligned allocations; doubly-linked block list for O(1) coalesce.
 */
typedef struct __attribute__((aligned(8))) header {
    size_t         size;    /* usable bytes (excludes this header) */
    struct header* prev;
    struct header* next;
    int            is_free;
    uint32_t       magic;   /* 0xDEADBEEF when alive */
} header_t;

#define MAGIC_ALIVE 0xDEADBEEF
#define ALIGN8(x)   (((x) + 7) & ~7u)

static header_t* head = NULL;
static uint8_t* heap_base = NULL;
static size_t heap_capacity = 0;
static volatile uint32_t heap_lock;
#define HEAP_INIT_SIZE (32 * 1024 * 1024)

/* Serialize heap metadata across CPUs and prevent same-CPU IRQ re-entry. */
static uint32_t heap_lock_irqsave(void) {
    uint32_t flags;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    while (__sync_lock_test_and_set(&heap_lock, 1u)) {
        while (heap_lock) __asm__ volatile("pause");
    }
    return flags;
}

static void heap_unlock_irqrestore(uint32_t flags) {
    __sync_lock_release(&heap_lock);
    if (flags & (1u << 9))
        __asm__ volatile("sti" ::: "memory");
}

static int heap_header_valid(const header_t* block) {
    if (!block || !heap_base || !heap_capacity) return 0;
    uintptr_t base = (uintptr_t)heap_base;
    uintptr_t end = base + heap_capacity;
    uintptr_t address = (uintptr_t)block;
    return address >= base &&
           address <= end - sizeof(header_t) &&
           ((address - base) & 7u) == 0;
}

static header_t* heap_find_block(void* ptr) {
    if (!ptr || !heap_base) return NULL;
    uintptr_t base = (uintptr_t)heap_base;
    uintptr_t end = base + heap_capacity;
    uintptr_t address = (uintptr_t)ptr;
    if (address < base + sizeof(header_t) || address >= end)
        return NULL;

    size_t limit = heap_capacity / sizeof(header_t);
    for (header_t* b = head; b && limit--; b = b->next) {
        if (!heap_header_valid(b) || b->magic != MAGIC_ALIVE)
            return NULL;
        if ((void*)(b + 1) == ptr) return b;
        if (b->next && !heap_header_valid(b->next))
            return NULL;
    }
    return NULL;
}
int kheap_init(void) {
    head = NULL;

    /* The allocator's block list assumes one contiguous virtual range.
     * Reserve a genuinely contiguous physical run; never silently discard
     * individual frame addresses and pretend they form a linear heap. */
    uint32_t heap_bytes = HEAP_INIT_SIZE;
    void* heap_start = NULL;
    while (heap_bytes >= (1024u * 1024u)) {
        heap_start = pmm_alloc_contiguous(heap_bytes / PMM_FRAME_SIZE);
        if (heap_start) break;
        heap_bytes /= 2u;
    }
    if (!heap_start) return 0;

    heap_base       = (uint8_t*)heap_start;
    heap_capacity   = heap_bytes;
    head            = (header_t*)heap_start;
    head->size      = heap_bytes - sizeof(header_t);
    head->prev      = NULL;
    head->next      = NULL;
    head->is_free   = 1;
    head->magic     = MAGIC_ALIVE;
    return 1;
}

static void* kmalloc_unlocked(size_t size) {
    if (!size || size > (size_t)-1 - 7u || !head) return NULL;
    size = ALIGN8(size);

    /* Best-fit: find the smallest free block that fits */
    header_t* best = NULL;
    size_t limit = heap_capacity / sizeof(header_t);
    for (header_t* b = head; b && limit--; b = b->next) {
        if (!heap_header_valid(b) || b->magic != MAGIC_ALIVE ||
            (b->next && (!heap_header_valid(b->next) ||
                         b->next->magic != MAGIC_ALIVE)))
            break; /* heap corrupt */
        if (b->is_free && b->size >= size) {
            if (!best || b->size < best->size)
                best = b;
            if (best->size == size) break; /* perfect fit, stop early */
        }
    }
    if (!best) return NULL;

    /* Split if enough room for a new header + at least 8 bytes */
    if (best->size >= size &&
        best->size - size > sizeof(header_t) + 8u) {
        header_t* split = (header_t*)((uint8_t*)best + sizeof(header_t) + size);
        split->size    = best->size - size - sizeof(header_t);
        split->is_free = 1;
        split->magic   = MAGIC_ALIVE;
        split->prev    = best;
        split->next    = best->next;
        if (best->next) best->next->prev = split;
        best->next = split;
        best->size = size;
    }
    best->is_free = 0;
    return (void*)(best + 1);
}

void* kmalloc(size_t size) {
    uint32_t flags = heap_lock_irqsave();
    void* result = kmalloc_unlocked(size);
    heap_unlock_irqrestore(flags);
    return result;
}

static void kfree_unlocked(void* ptr) {
    if (!ptr) return;
    header_t* b = heap_find_block(ptr);
    if (!b || b->is_free) return; /* reject foreign pointers and double frees */
    b->is_free = 1;

    /* Coalesce with next */
    if (heap_header_valid(b->next) && b->next->prev == b &&
        b->next->is_free && b->next->magic == MAGIC_ALIVE) {
        header_t* nx = b->next;
        b->size += sizeof(header_t) + nx->size;
        header_t* after = nx->next;
        if (after && (!heap_header_valid(after) ||
                      after->magic != MAGIC_ALIVE))
            after = NULL;
        b->next = after;
        if (after) after->prev = b;
        nx->magic = 0; /* invalidate merged block */
    }

    /* Coalesce with previous */
    if (heap_header_valid(b->prev) && b->prev->next == b &&
        b->prev->is_free && b->prev->magic == MAGIC_ALIVE) {
        header_t* pv = b->prev;
        pv->size += sizeof(header_t) + b->size;
        header_t* after = b->next;
        if (after && (!heap_header_valid(after) ||
                      after->magic != MAGIC_ALIVE))
            after = NULL;
        pv->next = after;
        if (after) after->prev = pv;
        b->magic = 0;
    }
}

void kfree(void* ptr) {
    uint32_t flags = heap_lock_irqsave();
    kfree_unlocked(ptr);
    heap_unlock_irqrestore(flags);
}

void* krealloc(void* ptr, size_t newsize) {
    uint32_t flags = heap_lock_irqsave();
    if (!ptr) {
        void* result = kmalloc_unlocked(newsize);
        heap_unlock_irqrestore(flags);
        return result;
    }
    if (!newsize) {
        kfree_unlocked(ptr);
        heap_unlock_irqrestore(flags);
        return NULL;
    }
    if (newsize > (size_t)-1 - 7u) {
        heap_unlock_irqrestore(flags);
        return NULL;
    }
    if ((uint32_t)ptr == 0xF000FF53) {
        extern void terminal_printf(const char*, ...);
        heap_unlock_irqrestore(flags);
        terminal_printf("FATAL: krealloc got 0xF000FF53 from %x\n", __builtin_return_address(0));
        for (;;) __asm__ volatile("cli; hlt");
    }

    header_t* b = heap_find_block(ptr);
    if (!b || b->is_free) {
        heap_unlock_irqrestore(flags);
        return NULL;
    }
    newsize = ALIGN8(newsize);

    /* Already fits in current block */
    if (b->size >= newsize) {
        heap_unlock_irqrestore(flags);
        return ptr;
    }

    /* Try to absorb the next free block */
    if (heap_header_valid(b->next) && b->next->prev == b &&
        b->next->is_free &&
        b->size + sizeof(header_t) + b->next->size >= newsize) {
        header_t* nx = b->next;
        b->size += sizeof(header_t) + nx->size;
        header_t* after = nx->next;
        if (after && (!heap_header_valid(after) ||
                      after->magic != MAGIC_ALIVE))
            after = NULL;
        b->next = after;
        if (after) after->prev = b;
        nx->magic = 0;
        /* Re-split if oversized */
        if (b->size >= newsize &&
            b->size - newsize > sizeof(header_t) + 8u) {
            header_t* split = (header_t*)((uint8_t*)b + sizeof(header_t) + newsize);
            split->size    = b->size - newsize - sizeof(header_t);
            split->is_free = 1;
            split->magic   = MAGIC_ALIVE;
            split->prev    = b;
            split->next    = b->next;
            if (b->next) b->next->prev = split;
            b->next = split;
            b->size = newsize;
        }
        heap_unlock_irqrestore(flags);
        return ptr;
    }

    void* n = kmalloc_unlocked(newsize);
    if (!n) {
        heap_unlock_irqrestore(flags);
        return NULL;
    }
    memcpy(n, ptr, b->size);
    kfree_unlocked(ptr);
    heap_unlock_irqrestore(flags);
    return n;
}

void kheap_stats(uint32_t* used_out, uint32_t* free_out, uint32_t* blocks_out) {
    uint32_t flags = heap_lock_irqsave();
    uint32_t used = 0, free = 0, blks = 0;
    size_t limit = heap_capacity / sizeof(header_t);
    for (header_t* b = head; b && limit--; b = b->next) {
        if (!heap_header_valid(b) || b->magic != MAGIC_ALIVE ||
            (b->next && (!heap_header_valid(b->next) ||
                         b->next->magic != MAGIC_ALIVE)))
            break;
        blks++;
        if (b->is_free) free += (uint32_t)b->size;
        else            used += (uint32_t)b->size;
    }
    if (used_out)   *used_out   = used;
    if (free_out)   *free_out   = free;
    if (blocks_out) *blocks_out = blks;
    heap_unlock_irqrestore(flags);
}
