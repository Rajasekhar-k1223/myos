#ifndef ELSEA_X86_64_DEFERRED_WORK64_H
#define ELSEA_X86_64_DEFERRED_WORK64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DEFERRED_WORK_CAPACITY 64

typedef void (*deferred_work_fn_t)(void* arg);

typedef struct {
    deferred_work_fn_t fn;
    void*              arg;
    uint32_t           id;
} deferred_work_item_t;

typedef struct {
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    uint64_t total_enqueued;
    uint64_t total_executed;
    uint64_t total_overflows;
} deferred_work_stats_t;

void     deferred_work_init(void);
int      deferred_work_enqueue(deferred_work_fn_t fn, void* arg);
uint32_t deferred_work_poll(uint32_t max_items);
uint32_t deferred_work_pending(void);
void     deferred_work_get_stats(deferred_work_stats_t* out_stats);
void     deferred_work_test(void);

#endif /* ELSEA_X86_64_DEFERRED_WORK64_H */

