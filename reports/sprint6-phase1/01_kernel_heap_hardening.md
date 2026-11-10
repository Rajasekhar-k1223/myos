# ELSEA OS — Sprint 6 Phase 1: Report 01
# Kernel Heap Hardening & Concurrency Primitives

## 1. Executive Summary

Prior to Sprint 6 Phase 1, the 64-bit kernel heap (`kmalloc64()` and `kfree64()`) operated without mutual exclusion primitives. As identified during the Sprint 6 Phase 0 Network Architecture Audit, introducing network packet processing introduces asynchronous execution paths (such as timer ticks, hardware interrupt handlers, or future preemption) that can interrupt or interleave with heap allocation requests. Without thread-safe locking, concurrent heap access causes heap linked-list metadata corruption, double-frees, or memory leaks.

In Phase 1, we implemented native x86-64 atomic spinlock primitives (`spinlock64_t`) and integrated fine-grained interrupt-safe locking into the kernel heap manager.

---

## 2. Spinlock Architecture (`spinlock64_t`)

The spinlock abstraction is defined in `src/arch/x86_64/cpu/spinlock64.h`. It utilizes the GCC atomic built-in `__atomic_test_and_set` backed by x86-64 bus-locked instructions (`lock bts` or `xchg`) along with hardware CPU pipeline yielding (`pause` instruction).

### 2.1 Type Definition

```c
typedef struct {
    volatile uint32_t lock;
} spinlock64_t;

#define SPINLOCK64_INIT ((spinlock64_t){ .lock = 0 })
```

### 2.2 Core Primitives

1. **`spinlock64_acquire(spinlock64_t *lock)`**:
   Spins using CPU `pause` instructions until the atomic flag transitions from 0 to 1 with acquire memory ordering (`__ATOMIC_ACQUIRE`).
2. **`spinlock64_release(spinlock64_t *lock)`**:
   Clears the lock flag using release memory ordering (`__ATOMIC_RELEASE`).
3. **`spinlock64_irqsave(spinlock64_t *lock, uint64_t *flags)`**:
   Safely captures the CPU EFLAGS register via `pushfq; pop %0`, disables CPU interrupts (`cli`), and acquires the spinlock. This guarantees that an ISR on the local CPU cannot preempt code already holding the lock, preventing deadlocks.
4. **`spinlock64_irqrestore(spinlock64_t *lock, uint64_t flags)`**:
   Releases the spinlock and restores the previous EFLAGS state via `push %0; popfq`, selectively re-enabling interrupts only if they were enabled prior to acquiring the lock.

---

## 3. Kernel Heap Concurrency Integration (`heap64.c`)

The x86-64 kernel heap manages free memory blocks via a doubly-linked list (`heap_block_t`).

### 3.1 Lock State and Reentrancy Protection

A dedicated static spinlock guards all heap metadata:
```c
static spinlock64_t heap_lock = SPINLOCK64_INIT;
```

To eliminate recursive deadlocks when internal heap routines require memory or during complex coalescing, `heap64.c` separates the interface into:
- **`kmalloc64_locked()` / `kfree64_locked()`**: Internal helper functions assuming `heap_lock` is already held.
- **`kmalloc64()` / `kfree64()`**: Public entry points that invoke `spinlock64_irqsave(&heap_lock, &flags)` and restore EFLAGS on exit.

```c
void *kmalloc64(size_t size) {
    if (size == 0) return NULL;
    uint64_t flags;
    spinlock64_irqsave(&heap_lock, &flags);
    void *ptr = kmalloc64_locked(size);
    spinlock64_irqrestore(&heap_lock, flags);
    return ptr;
}

void kfree64(void *ptr) {
    if (!ptr) return;
    uint64_t flags;
    spinlock64_irqsave(&heap_lock, &flags);
    kfree64_locked(ptr);
    spinlock64_irqrestore(&heap_lock, flags);
}
```

---

## 4. Concurrency Verification Test Suite

During boot initialization, `heap64_test_concurrency()` executes a multi-stage validation test:

| Test ID | Procedure | Expected | Result |
| :--- | :--- | :--- | :--- |
| **TEST-NET-01** | Atomic acquire/release validation | Lock transitions 0 -> 1 -> 0 cleanly | **PASS** |
| **TEST-NET-02** | Flag preservation across `irqsave/irqrestore` | EFLAGS IF bit accurately saved & restored | **PASS** |
| **TEST-NET-03** | Multiblock allocation & coalescing | 4 blocks allocated, verified, freed & merged | **PASS** |
| **TEST-NET-04** | Residual lock state verification | `heap_lock.lock == 0` post-operations | **PASS** |

### Console Verification Evidence:
```text
[HEAP64] Running heap concurrency & spinlock validation...
[HEAP64] Test 1: Spinlock acquire/release: OK
[HEAP64] Test 2: Irqsave/irqrestore flag preservation: OK
[HEAP64] Test 3: Multiblock concurrent alloc/free: OK
[HEAP64] Test 4: Spinlock residual check: OK (lock=0)
[HEAP64] Concurrency test passed.
```

---

## 5. Security & Stability Assessment

1. **Deadlock Elimination**: By masking interrupts (`cli`) during heap lock acquisition, ISR contexts cannot re-enter `kmalloc64()` while a interrupted thread is within an allocation critical section.
2. **Double Free Protection**: Free block validation inspects block headers under lock protection, safely rejecting invalid pointers or corruption.
3. **Multi-Core Readiness**: Although ELSEA OS currently runs in uniprocessor mode (BSP), `spinlock64_t` uses atomic bus-locking instructions compatible with symmetric multiprocessing (SMP) in future sprints.
