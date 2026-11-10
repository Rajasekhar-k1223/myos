#ifndef ELSEA_X86_64_SPINLOCK64_H
#define ELSEA_X86_64_SPINLOCK64_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Native 64-bit Kernel Spinlock
 * Uses atomic builtins and x86 pause instruction.
 */
typedef struct {
    volatile uint32_t lock;
} spinlock64_t;

#define SPINLOCK64_INIT { .lock = 0 }

static inline void spinlock64_init(spinlock64_t* lock) {
    if (lock) {
        lock->lock = 0;
    }
}

static inline uint64_t cpu64_interrupt_save(void) {
    uint64_t rflags;
    __asm__ volatile ("pushfq\n\tpop %0\n\tcli" : "=r"(rflags) : : "memory");
    return rflags;
}

static inline void cpu64_interrupt_restore(uint64_t rflags) {
    __asm__ volatile ("push %0\n\tpopfq" : : "r"(rflags) : "memory");
}

static inline void spinlock64_acquire(spinlock64_t* lock) {
    if (!lock) return;
    while (__atomic_test_and_set(&lock->lock, __ATOMIC_ACQUIRE)) {
        __asm__ volatile ("pause");
    }
}

static inline bool spinlock64_try_acquire(spinlock64_t* lock) {
    if (!lock) return false;
    return !__atomic_test_and_set(&lock->lock, __ATOMIC_ACQUIRE);
}

static inline void spinlock64_release(spinlock64_t* lock) {
    if (!lock) return;
    __atomic_clear(&lock->lock, __ATOMIC_RELEASE);
}

static inline uint64_t spinlock64_acquire_irqsave(spinlock64_t* lock) {
    uint64_t rflags = cpu64_interrupt_save();
    spinlock64_acquire(lock);
    return rflags;
}

static inline void spinlock64_release_irqrestore(spinlock64_t* lock, uint64_t rflags) {
    spinlock64_release(lock);
    cpu64_interrupt_restore(rflags);
}

static inline bool spinlock64_is_locked(const spinlock64_t* lock) {
    if (!lock) return false;
    return (lock->lock != 0);
}

#endif /* ELSEA_X86_64_SPINLOCK64_H */

