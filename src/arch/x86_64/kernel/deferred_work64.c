#include "deferred_work64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"

static deferred_work_item_t s_queue[DEFERRED_WORK_CAPACITY];
static uint32_t s_head = 0;
static uint32_t s_tail = 0;
static uint32_t s_count = 0;
static uint64_t s_total_enqueued = 0;
static uint64_t s_total_executed = 0;
static uint64_t s_total_overflows = 0;
static spinlock64_t s_queue_lock = SPINLOCK64_INIT;

void deferred_work_init(void) {
    spinlock64_init(&s_queue_lock);
    s_head = 0;
    s_tail = 0;
    s_count = 0;
    s_total_enqueued = 0;
    s_total_executed = 0;
    s_total_overflows = 0;
    for (size_t i = 0; i < DEFERRED_WORK_CAPACITY; i++) {
        s_queue[i].fn = NULL;
        s_queue[i].arg = NULL;
        s_queue[i].id = 0;
    }
    serial64_print("[DEFERRED_WORK] Initialized bounded bottom-half work queue (Capacity: 64)\n");
}

int deferred_work_enqueue(deferred_work_fn_t fn, void* arg) {
    if (!fn) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_queue_lock);

    if (s_count >= DEFERRED_WORK_CAPACITY) {
        s_total_overflows++;
        spinlock64_release_irqrestore(&s_queue_lock, flags);
        serial64_print("[DEFERRED_WORK] WARN: Deferred work queue full, dropping work item!\n");
        return -1;
    }

    s_queue[s_tail].fn = fn;
    s_queue[s_tail].arg = arg;
    s_queue[s_tail].id = (uint32_t)(s_total_enqueued + 1);

    s_tail = (s_tail + 1) % DEFERRED_WORK_CAPACITY;
    s_count++;
    s_total_enqueued++;

    spinlock64_release_irqrestore(&s_queue_lock, flags);
    return 0;
}

uint32_t deferred_work_poll(uint32_t max_items) {
    if (max_items == 0) max_items = DEFERRED_WORK_CAPACITY;

    uint32_t executed = 0;

    while (executed < max_items) {
        deferred_work_item_t item;
        item.fn = NULL;

        uint64_t flags = spinlock64_acquire_irqsave(&s_queue_lock);
        if (s_count > 0) {
            item = s_queue[s_head];
            s_head = (s_head + 1) % DEFERRED_WORK_CAPACITY;
            s_count--;
        }
        spinlock64_release_irqrestore(&s_queue_lock, flags);

        if (!item.fn) {
            break; /* Queue empty */
        }

        /* Execute work function outside the lock and with interrupts in caller's state */
        item.fn(item.arg);
        executed++;

        /* Update executed counter under lock */
        flags = spinlock64_acquire_irqsave(&s_queue_lock);
        s_total_executed++;
        spinlock64_release_irqrestore(&s_queue_lock, flags);
    }

    return executed;
}

uint32_t deferred_work_pending(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_queue_lock);
    uint32_t c = s_count;
    spinlock64_release_irqrestore(&s_queue_lock, flags);
    return c;
}

void deferred_work_get_stats(deferred_work_stats_t* out_stats) {
    if (!out_stats) return;

    uint64_t flags = spinlock64_acquire_irqsave(&s_queue_lock);
    out_stats->head = s_head;
    out_stats->tail = s_tail;
    out_stats->count = s_count;
    out_stats->total_enqueued = s_total_enqueued;
    out_stats->total_executed = s_total_executed;
    out_stats->total_overflows = s_total_overflows;
    spinlock64_release_irqrestore(&s_queue_lock, flags);
}

/* ──────────────────────────────────────────────────────────────────────────
   Deferred Work Verification Suite
   ────────────────────────────────────────────────────────────────────────── */
static volatile uint32_t s_test_counter = 0;

static void test_work_handler(void* arg) {
    uint32_t increment = (uint32_t)(uintptr_t)arg;
    s_test_counter += increment;
}

void deferred_work_test(void) {
    serial64_print("[DEFERRED-TEST] Starting Deferred Work Queue verification...\n");

    s_test_counter = 0;

    /* Subtest 1: Basic enqueue and execute */
    int enq1 = deferred_work_enqueue(test_work_handler, (void*)(uintptr_t)10);
    int enq2 = deferred_work_enqueue(test_work_handler, (void*)(uintptr_t)25);
    if (enq1 != 0 || enq2 != 0) {
        serial64_print("[DEFERRED-TEST] FAIL: Enqueue failed!\n");
        return;
    }
    if (deferred_work_pending() != 2) {
        serial64_print("[DEFERRED-TEST] FAIL: Pending count mismatch!\n");
        return;
    }

    uint32_t done = deferred_work_poll(10);
    if (done != 2 || s_test_counter != 35) {
        serial64_printf("[DEFERRED-TEST] FAIL: Executed %u items, counter=%u (expected 35)!\n", done, s_test_counter);
        return;
    }
    serial64_print("[DEFERRED-TEST] Subtest 1 (Basic Enqueue & Poll): PASS\n");

    /* Subtest 2: Queue saturation and overflow rejection */
    uint32_t initial_overflows = (uint32_t)s_total_overflows;
    for (uint32_t i = 0; i < DEFERRED_WORK_CAPACITY; i++) {
        int res = deferred_work_enqueue(test_work_handler, (void*)(uintptr_t)1);
        if (res != 0) {
            serial64_printf("[DEFERRED-TEST] FAIL: Legitimate enqueue %u failed!\n", i);
            return;
        }
    }
    /* 65th enqueue must fail and record overflow */
    int ovf_res = deferred_work_enqueue(test_work_handler, (void*)(uintptr_t)100);
    if (ovf_res == 0 || s_total_overflows != initial_overflows + 1) {
        serial64_print("[DEFERRED-TEST] FAIL: Queue overflow was not detected and rejected!\n");
        return;
    }
    serial64_print("[DEFERRED-TEST] Subtest 2 (Saturation & Overflow Rejection): PASS\n");

    /* Subtest 3: Drain all items and verify recovery */
    uint32_t drained = deferred_work_poll(0);
    if (drained != DEFERRED_WORK_CAPACITY) {
        serial64_printf("[DEFERRED-TEST] FAIL: Expected to drain %d, drained %u\n", DEFERRED_WORK_CAPACITY, drained);
        return;
    }
    if (deferred_work_pending() != 0) {
        serial64_print("[DEFERRED-TEST] FAIL: Queue not empty after drain!\n");
        return;
    }

    /* Verify subsequent enqueue succeeds after drain */
    s_test_counter = 0;
    int post_drain = deferred_work_enqueue(test_work_handler, (void*)(uintptr_t)42);
    if (post_drain != 0) {
        serial64_print("[DEFERRED-TEST] FAIL: Enqueue after drain failed!\n");
        return;
    }
    deferred_work_poll(1);
    if (s_test_counter != 42) {
        serial64_print("[DEFERRED-TEST] FAIL: Post-drain work execution failed!\n");
        return;
    }
    serial64_print("[DEFERRED-TEST] Subtest 3 (Post-Drain Recovery): PASS\n");

    serial64_print("[DEFERRED-TEST] ALL DEFERRED WORK TESTS PASSED.\n");
}

