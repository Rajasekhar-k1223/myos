# ELSEA OS – Sprint 6 Phase 6: Report 10
# Kernel Concurrency, Spinlock Architecture & IRQ Safety

## 1. Concurrency Primitives

Network packet processing in ELSEA OS can occur in two distinct execution contexts:
1. **Interrupt / Deferred Work Context**: Inbound packets received via Intel e1000 descriptor rings or deferred timer polling.
2. **Synchronous Kernel Thread Context**: Application calls to `tcp64_connect()`, `tcp64_send()`, `tcp64_recv()`, or `tcp64_close()`.

To protect shared TCB table structures without deadlocking when an interrupt fires while a kernel thread holds a lock, ELSEA OS mandates the `spinlock64_acquire_irqsave` pattern.

## 2. Lock Acquisition Pattern

```c
static spinlock64_t s_tcp_lock = {0};

/* Example from tcp64_send */
int tcp64_send(int conn_id, const void* data, size_t len) {
    if (conn_id < 0 || conn_id >= TCP_MAX_CONNS || !data || len == 0) return -1;

    uint64_t flags = spinlock64_acquire_irqsave(&s_tcp_lock);
    tcp_conn_t* conn = &s_conns[conn_id];
    if (!conn->in_use || conn->state != TCP_STATE_ESTABLISHED) {
        spinlock64_release_irqrestore(&s_tcp_lock, flags);
        return -1;
    }

    /* Perform atomic TCB updates & transmission staging */
    ...

    spinlock64_release_irqrestore(&s_tcp_lock, flags);
    return bytes_sent;
}
```

### Spinlock Guarantees
- `spinlock64_acquire_irqsave()` saves the CPU `RFLAGS` register (specifically the Interrupt Enable Flag `IF`) and disables local maskable interrupts (`cli`) before acquiring the atomic lock variable via `__atomic_test_and_set`.
- `spinlock64_release_irqrestore()` releases the lock and restores `RFLAGS`, preserving the original interrupt state.
- Nested or reentrant invocations on the same core do not clobber interrupt states of outer scopes.

## 3. Atomic State Invariants

1. **TCB Slot Allocation**: Protected under `s_tcp_lock`; no two threads can claim the same slot concurrently.
2. **Ring Buffer Indices**: `rx_head`, `rx_tail`, `rx_len` are modified exclusively under spinlock protection.
3. **Sequence Counters**: Updates to `snd_una`, `snd_nxt`, and `rcv_nxt` are serialized, preventing sequence anomalies.
