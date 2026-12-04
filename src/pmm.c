#include "pmm.h"
#include "multiboot.h"
#include "string.h"

#define PMM_BITMAP_WORDS (PMM_MAX_FRAMES / 32u)
#define PMM_PHYS_LIMIT   0x100000000ULL
/* paging_init() currently identity maps RAM only below the 3 GiB MMIO split. */
#define PMM_ALLOC_LIMIT_FRAMES (0xC0000000u / PMM_FRAME_SIZE)

static uint32_t pmm_bitmap[PMM_BITMAP_WORDS];
/* Tracks frames returned by pmm_alloc_frame(), so reserved frames cannot be
 * accidentally released by a duplicate or invalid pmm_free_frame() call. */
static uint32_t pmm_alloc_bitmap[PMM_BITMAP_WORDS];
static uint32_t pmm_used_frames;
static uint32_t pmm_max_frames;
static volatile uint32_t pmm_lock;

/* Preserve the caller's IF state while serializing allocator operations.
 * Disabling local interrupts before taking the SMP spinlock prevents an IRQ
 * on this CPU from deadlocking if it also touches the PMM. */
static inline uint32_t pmm_lock_irqsave(void) {
    uint32_t flags;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    while (__sync_lock_test_and_set(&pmm_lock, 1u)) {
        while (pmm_lock) __asm__ volatile("pause");
    }
    return flags;
}

static inline void pmm_unlock_irqrestore(uint32_t flags) {
    __sync_lock_release(&pmm_lock);
    if (flags & (1u << 9))
        __asm__ volatile("sti" ::: "memory");
}

static inline int pmm_frame_valid(uint32_t frame) {
    return frame < PMM_MAX_FRAMES;
}

static inline void pmm_set(uint32_t frame) {
    if (pmm_frame_valid(frame))
        pmm_bitmap[frame >> 5] |= (1u << (frame & 31u));
}

static inline void pmm_clear(uint32_t frame) {
    if (pmm_frame_valid(frame))
        pmm_bitmap[frame >> 5] &= ~(1u << (frame & 31u));
}

static inline int pmm_test(uint32_t frame) {
    if (!pmm_frame_valid(frame)) return 1;
    return (pmm_bitmap[frame >> 5] & (1u << (frame & 31u))) != 0;
}

static inline void pmm_alloc_set(uint32_t frame) {
    pmm_alloc_bitmap[frame >> 5] |= (1u << (frame & 31u));
}

static inline void pmm_alloc_clear(uint32_t frame) {
    pmm_alloc_bitmap[frame >> 5] &= ~(1u << (frame & 31u));
}

static inline int pmm_alloc_test(uint32_t frame) {
    return (pmm_alloc_bitmap[frame >> 5] & (1u << (frame & 31u))) != 0;
}

/* A usable map entry only releases complete pages. A reserved entry reserves
 * every page it touches, including partially covered first/last pages. */
static void pmm_apply_mmap_entry(const struct mb2_mmap_entry* e) {
    uint64_t start = e->addr;
    uint64_t length = e->len;
    if (!length || start >= PMM_PHYS_LIMIT) return;

    uint64_t end = start + length;
    if (end < start || end > PMM_PHYS_LIMIT)
        end = PMM_PHYS_LIMIT;

    if (e->type == MB2_MMAP_AVAILABLE) {
        uint64_t first = (start + PMM_FRAME_SIZE - 1u) &
                         ~((uint64_t)PMM_FRAME_SIZE - 1u);
        uint64_t last = end & ~((uint64_t)PMM_FRAME_SIZE - 1u);
        if (first >= last) return;

        uint32_t first_frame = (uint32_t)(first / PMM_FRAME_SIZE);
        uint32_t last_frame = (uint32_t)(last / PMM_FRAME_SIZE);
        if (last_frame > PMM_MAX_FRAMES) last_frame = PMM_MAX_FRAMES;

        for (uint32_t frame = first_frame; frame < last_frame; ++frame)
            pmm_clear(frame);
        if (last_frame > pmm_max_frames)
            pmm_max_frames = last_frame;
    } else {
        uint64_t first = start / PMM_FRAME_SIZE;
        uint64_t last = (end + PMM_FRAME_SIZE - 1u) / PMM_FRAME_SIZE;
        if (last > PMM_MAX_FRAMES) last = PMM_MAX_FRAMES;
        for (uint32_t frame = (uint32_t)first;
             frame < (uint32_t)last; ++frame)
            pmm_set(frame);
    }
}

/*
 * mmap_tag_addr points to the first mmap entry (the 16-byte tag header is
 * excluded). entry_size is supplied by Multiboot2; total_bytes is the number
 * of bytes remaining in the tag after that header.
 *
 * This allocator intentionally manages only the 32-bit physical address
 * space. Multiboot2's 64-bit ranges are parsed without truncation and capped
 * at 4 GiB; memory above that limit is not exposed by this 32-bit PMM.
 */
void pmm_init(uint32_t mmap_tag_addr, uint32_t entry_size,
              uint32_t total_bytes) {
    uint32_t flags = pmm_lock_irqsave();

    memset(pmm_bitmap, 0xFF, sizeof(pmm_bitmap));
    memset(pmm_alloc_bitmap, 0, sizeof(pmm_alloc_bitmap));
    pmm_max_frames = 0;
    pmm_used_frames = 0;

    if (mmap_tag_addr && entry_size >= sizeof(struct mb2_mmap_entry) &&
        total_bytes >= entry_size) {
        uint32_t count = total_bytes / entry_size;

        /* Pass 1: release usable complete frames. */
        for (uint32_t n = 0; n < count; ++n) {
            const struct mb2_mmap_entry* e =
                (const struct mb2_mmap_entry*)(uintptr_t)
                (mmap_tag_addr + n * entry_size);
            if (e->type == MB2_MMAP_AVAILABLE)
                pmm_apply_mmap_entry(e);
        }

        /* Pass 2: re-reserve non-usable entries, so overlapping reserved
         * ranges can never be made allocatable by entry ordering. */
        for (uint32_t n = 0; n < count; ++n) {
            const struct mb2_mmap_entry* e =
                (const struct mb2_mmap_entry*)(uintptr_t)
                (mmap_tag_addr + n * entry_size);
            if (e->type != MB2_MMAP_AVAILABLE)
                pmm_apply_mmap_entry(e);
        }
    }

    /* Keep low-memory firmware structures and all kernel sections/stack safe. */
    extern char _kernel_end[];
    uint64_t kernel_end = (uint32_t)(uintptr_t)_kernel_end;
    kernel_end = (kernel_end + PMM_FRAME_SIZE - 1u) &
                 ~((uint64_t)PMM_FRAME_SIZE - 1u);
    if (kernel_end < 0x200000ULL) kernel_end = 0x200000ULL;
    uint32_t kernel_frames = (uint32_t)(kernel_end / PMM_FRAME_SIZE);
    if (kernel_frames > PMM_MAX_FRAMES) kernel_frames = PMM_MAX_FRAMES;
    for (uint32_t frame = 0; frame < kernel_frames; ++frame)
        pmm_set(frame);

    /* Count the actual reserved frames in the managed physical range. */
    for (uint32_t frame = 0; frame < pmm_max_frames; ++frame)
        if (pmm_test(frame)) ++pmm_used_frames;

    pmm_unlock_irqrestore(flags);
}

/* Reserve a physical byte range, rounding outward to page boundaries.
 * The 64-bit end calculation prevents start+size wraparound at 4 GiB. */
void pmm_mark_used(uint32_t start, uint32_t size) {
    if (!size) return;

    uint64_t first = (uint64_t)start / PMM_FRAME_SIZE;
    uint64_t end_addr = (uint64_t)start + (uint64_t)size;
    if (end_addr > PMM_PHYS_LIMIT) end_addr = PMM_PHYS_LIMIT;
    uint64_t last = (end_addr + PMM_FRAME_SIZE - 1u) / PMM_FRAME_SIZE;
    if (last > PMM_MAX_FRAMES) last = PMM_MAX_FRAMES;

    uint32_t flags = pmm_lock_irqsave();
    for (uint32_t frame = (uint32_t)first;
         frame < (uint32_t)last; ++frame) {
        if (!pmm_test(frame)) {
            pmm_set(frame);
            if (frame < pmm_max_frames) ++pmm_used_frames;
        }
        pmm_alloc_clear(frame);
    }
    pmm_unlock_irqrestore(flags);
}

void* pmm_alloc_frame(void) {
    uint32_t flags = pmm_lock_irqsave();
    uint32_t alloc_limit = pmm_max_frames;
    if (alloc_limit > PMM_ALLOC_LIMIT_FRAMES)
        alloc_limit = PMM_ALLOC_LIMIT_FRAMES;
    for (uint32_t frame = 0; frame < alloc_limit; ++frame) {
        if (!pmm_test(frame)) {
            pmm_set(frame);
            pmm_alloc_set(frame);
            ++pmm_used_frames;
            pmm_unlock_irqrestore(flags);
            return (void*)(uintptr_t)(frame * PMM_FRAME_SIZE);
        }
    }
    pmm_unlock_irqrestore(flags);
    return 0;
}

/* Allocate a physically contiguous run for consumers such as the early heap,
 * which require one linear region rather than unrelated individual frames. */
void* pmm_alloc_contiguous(uint32_t frame_count) {
    if (!frame_count) return 0;

    uint32_t flags = pmm_lock_irqsave();
    uint32_t alloc_limit = pmm_max_frames;
    if (alloc_limit > PMM_ALLOC_LIMIT_FRAMES)
        alloc_limit = PMM_ALLOC_LIMIT_FRAMES;
    if (frame_count > alloc_limit) {
        pmm_unlock_irqrestore(flags);
        return 0;
    }

    uint32_t run_start = 0;
    uint32_t run_length = 0;

    for (uint32_t frame = 0; frame < alloc_limit; ++frame) {
        if (!pmm_test(frame)) {
            if (run_length == 0) run_start = frame;
            if (++run_length == frame_count) {
                for (uint32_t i = run_start; i < run_start + frame_count; ++i) {
                    pmm_set(i);
                    pmm_alloc_set(i);
                }
                pmm_used_frames += frame_count;
                pmm_unlock_irqrestore(flags);
                return (void*)(uintptr_t)(run_start * PMM_FRAME_SIZE);
            }
        } else {
            run_length = 0;
        }
    }

    pmm_unlock_irqrestore(flags);
    return 0;
}

void pmm_free_frame(void* addr) {
    uintptr_t physical = (uintptr_t)addr;
    if ((physical & (PMM_FRAME_SIZE - 1u)) != 0 ||
        physical >= PMM_PHYS_LIMIT)
        return;

    uint32_t frame = (uint32_t)(physical / PMM_FRAME_SIZE);
    uint32_t flags = pmm_lock_irqsave();
    if (frame < pmm_max_frames && pmm_alloc_test(frame)) {
        pmm_alloc_clear(frame);
        pmm_clear(frame);
        if (pmm_used_frames) --pmm_used_frames;
    }
    pmm_unlock_irqrestore(flags);
}

/* Early boot smoke test for single-frame and contiguous allocation.
 * It deliberately avoids dereferencing physical addresses; the allocator
 * returns identity-mapped physical pointers and paging is not enabled yet. */
int pmm_self_test(void) {
    uint32_t baseline = pmm_get_used_frames();
    void* frame = pmm_alloc_frame();
    if (!frame || ((uintptr_t)frame & (PMM_FRAME_SIZE - 1u)) ||
        pmm_get_used_frames() != baseline + 1u) {
        if (frame) pmm_free_frame(frame);
        return 0;
    }

    pmm_free_frame(frame);
    if (pmm_get_used_frames() != baseline)
        return 0;

    /* Invalid and duplicate frees must not alter allocator accounting. */
    pmm_free_frame(frame);
    pmm_free_frame((void*)((uintptr_t)frame + 1u));
    if (pmm_get_used_frames() != baseline)
        return 0;

    void* run = pmm_alloc_contiguous(2u);
    if (!run || ((uintptr_t)run & (PMM_FRAME_SIZE - 1u)) ||
        pmm_get_used_frames() != baseline + 2u) {
        if (run) {
            pmm_free_frame(run);
            pmm_free_frame((void*)((uintptr_t)run + PMM_FRAME_SIZE));
        }
        return 0;
    }

    if ((uintptr_t)run + PMM_FRAME_SIZE !=
        (uintptr_t)run + PMM_FRAME_SIZE) {
        pmm_free_frame(run);
        pmm_free_frame((void*)((uintptr_t)run + PMM_FRAME_SIZE));
        return 0;
    }

    pmm_free_frame(run);
    pmm_free_frame((void*)((uintptr_t)run + PMM_FRAME_SIZE));
    return pmm_get_used_frames() == baseline;
}

uint32_t pmm_get_used_frames(void) {
    uint32_t flags = pmm_lock_irqsave();
    uint32_t used = pmm_used_frames;
    pmm_unlock_irqrestore(flags);
    return used;
}

uint32_t pmm_get_max_frames(void) {
    uint32_t flags = pmm_lock_irqsave();
    uint32_t max = pmm_max_frames;
    pmm_unlock_irqrestore(flags);
    return max;
}
