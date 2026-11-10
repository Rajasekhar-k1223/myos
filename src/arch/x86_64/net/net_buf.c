#include "net_buf.h"
#include "../memory/dma64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"

static dma_buffer_t s_pool_dma;
static net_buf_t    s_pool[NET_BUF_POOL_CAPACITY];
static uint32_t     s_free_count = 0;
static spinlock64_t s_pool_lock = SPINLOCK64_INIT;
static bool         s_initialized = false;

int net_buf_pool_init(void) {
    if (s_initialized) return 0;

    spinlock64_init(&s_pool_lock);

    uint64_t total_bytes = (uint64_t)NET_BUF_POOL_CAPACITY * NET_BUF_SIZE;
    int res = dma64_alloc(total_bytes, 4096, DMA_MAX_32BIT_ADDR, DMA_FLAG_ZERO | DMA_FLAG_32BIT, &s_pool_dma);
    if (res != 0 || !s_pool_dma.virtual_address) {
        serial64_print("[NET_BUF] FATAL: Failed to allocate DMA pool for packet buffers!\n");
        return -1;
    }

    if (s_pool_dma.physical_address + total_bytes > DMA_MAX_32BIT_ADDR) {
        serial64_print("[NET_BUF] FATAL: DMA buffer pool exceeded 32-bit physical address limit!\n");
        dma64_free(&s_pool_dma);
        return -1;
    }

    for (uint32_t i = 0; i < NET_BUF_POOL_CAPACITY; i++) {
        s_pool[i].data = (uint8_t*)s_pool_dma.virtual_address + (i * NET_BUF_SIZE);
        s_pool[i].phys_addr = s_pool_dma.physical_address + (i * NET_BUF_SIZE);
        s_pool[i].len = 0;
        s_pool[i].capacity = NET_BUF_SIZE;
        s_pool[i].state = NET_BUF_STATE_FREE;
        s_pool[i].pool_index = (uint8_t)i;
        s_pool[i].flags = 0;
    }

    s_free_count = NET_BUF_POOL_CAPACITY;
    s_initialized = true;

    serial64_printf("[NET_BUF] Initialized %u packet buffers (Size: %u bytes each, DMA Phys: 0x%x - 0x%x)\n",
                    NET_BUF_POOL_CAPACITY, NET_BUF_SIZE,
                    s_pool_dma.physical_address,
                    s_pool_dma.physical_address + total_bytes - 1);

    return 0;
}

net_buf_t* net_buf_alloc(void) {
    if (!s_initialized) return NULL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_pool_lock);

    for (uint32_t i = 0; i < NET_BUF_POOL_CAPACITY; i++) {
        if (s_pool[i].state == NET_BUF_STATE_FREE) {
            s_pool[i].state = NET_BUF_STATE_ALLOCATED;
            s_pool[i].len = 0;
            s_pool[i].flags = 0;
            s_free_count--;
            spinlock64_release_irqrestore(&s_pool_lock, flags);
            return &s_pool[i];
        }
    }

    spinlock64_release_irqrestore(&s_pool_lock, flags);
    return NULL; /* Pool exhausted */
}

void net_buf_free(net_buf_t* buf) {
    if (!buf || !s_initialized) return;

    uint64_t flags = spinlock64_acquire_irqsave(&s_pool_lock);

    if (buf->pool_index >= NET_BUF_POOL_CAPACITY || &s_pool[buf->pool_index] != buf) {
        serial64_print("[NET_BUF] WARN: Attempted to free alien buffer pointer!\n");
        spinlock64_release_irqrestore(&s_pool_lock, flags);
        return;
    }

    buf->state = NET_BUF_STATE_FREE;
    buf->len = 0;
    buf->flags = 0;
    s_free_count++;

    spinlock64_release_irqrestore(&s_pool_lock, flags);
}

net_buf_t* net_buf_get_by_phys(uint64_t phys) {
    if (!s_initialized) return NULL;

    uint64_t pool_base = s_pool_dma.physical_address;
    uint64_t pool_end = pool_base + ((uint64_t)NET_BUF_POOL_CAPACITY * NET_BUF_SIZE);

    if (phys < pool_base || phys >= pool_end) {
        return NULL;
    }

    uint32_t idx = (uint32_t)((phys - pool_base) / NET_BUF_SIZE);
    if (idx < NET_BUF_POOL_CAPACITY) {
        return &s_pool[idx];
    }
    return NULL;
}

uint32_t net_buf_free_count(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_pool_lock);
    uint32_t count = s_free_count;
    spinlock64_release_irqrestore(&s_pool_lock, flags);
    return count;
}

void net_buf_test(void) {
    serial64_print("[NET_BUF-TEST] Starting DMA Packet Buffer pool tests...\n");

    if (!s_initialized) {
        if (net_buf_pool_init() != 0) {
            serial64_print("[NET_BUF-TEST] FAIL: Pool initialization failed!\n");
            return;
        }
    }

    uint32_t initial_free = net_buf_free_count();
    if (initial_free != NET_BUF_POOL_CAPACITY) {
        serial64_printf("[NET_BUF-TEST] FAIL: Initial free count is %u, expected %u\n", initial_free, NET_BUF_POOL_CAPACITY);
        return;
    }

    /* Subtest 1: Allocation and ownership check */
    net_buf_t* b1 = net_buf_alloc();
    net_buf_t* b2 = net_buf_alloc();
    if (!b1 || !b2 || b1 == b2) {
        serial64_print("[NET_BUF-TEST] FAIL: Dual allocation failed!\n");
        return;
    }
    if (b1->state != NET_BUF_STATE_ALLOCATED || b2->state != NET_BUF_STATE_ALLOCATED) {
        serial64_print("[NET_BUF-TEST] FAIL: Buffer state not ALLOCATED!\n");
        return;
    }
    if (b1->phys_addr > DMA_MAX_32BIT_ADDR || b2->phys_addr > DMA_MAX_32BIT_ADDR) {
        serial64_print("[NET_BUF-TEST] FAIL: Physical address exceeds 32-bit limit!\n");
        return;
    }
    serial64_print("[NET_BUF-TEST] Subtest 1 (Alloc & 32-bit DMA Bounds): PASS\n");

    /* Subtest 2: Physical address lookup */
    net_buf_t* lookup1 = net_buf_get_by_phys(b1->phys_addr);
    if (lookup1 != b1) {
        serial64_print("[NET_BUF-TEST] FAIL: Physical address lookup failed!\n");
        return;
    }
    serial64_print("[NET_BUF-TEST] Subtest 2 (Physical Address Lookup): PASS\n");

    /* Subtest 3: Memory write & sync barrier */
    for (uint32_t i = 0; i < 64; i++) {
        b1->data[i] = (uint8_t)(i ^ 0x5A);
    }
    net_buf_sync_to_device(b1);
    net_buf_sync_from_device(b1);
    bool data_ok = true;
    for (uint32_t i = 0; i < 64; i++) {
        if (b1->data[i] != (uint8_t)(i ^ 0x5A)) {
            data_ok = false;
            break;
        }
    }
    if (!data_ok) {
        serial64_print("[NET_BUF-TEST] FAIL: Buffer data corrupted during sync!\n");
        return;
    }
    serial64_print("[NET_BUF-TEST] Subtest 3 (Memory Barrier & Integrity): PASS\n");

    /* Free buffers */
    net_buf_free(b1);
    net_buf_free(b2);
    if (net_buf_free_count() != NET_BUF_POOL_CAPACITY) {
        serial64_print("[NET_BUF-TEST] FAIL: Free count mismatch after release!\n");
        return;
    }
    serial64_print("[NET_BUF-TEST] Subtest 4 (Buffer Recycling): PASS\n");

    serial64_print("[NET_BUF-TEST] ALL NET_BUF TESTS PASSED.\n");
}

