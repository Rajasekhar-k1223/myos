# ELSEA OS – Sprint 6 Phase 6: Report 04
# Transmission Control Block (TCB) & Buffer Management

## 1. Static TCB Pool Architecture

To guarantee deterministic real-time behavior and eliminate heap fragmentation, the ELSEA OS TCP engine maintains a bounded array of 16 Transmission Control Blocks in static BSS memory:

```c
#define TCP_MAX_CONNS          16
#define TCP_RX_BUF_SIZE        4096
#define TCP_TX_BUF_SIZE        4096

static tcp_conn_t s_conns[TCP_MAX_CONNS];
static spinlock64_t s_tcp_lock;
```

### Total Subsystem Memory Footprint
- Per TCB:
  - 4KB RX circular buffer (`rx_buf`)
  - 4KB TX staging buffer (`tx_buf`)
  - Control state, timers, sequence numbers: ~300 bytes
  - Total per TCB: ~8.5 KB
- Entire TCP Subsystem Footprint:
  - $16 \times 8.5\text{ KB} \approx 136\text{ KB}$ statically allocated in kernel BSS.
  - Zero dynamic allocations on heap during connection establishment, data flow, or termination.

## 2. Circular Ring Buffer Implementation

Both RX and TX queues utilize head/tail circular buffers to allow zero-copy sequential reading and writing:

```c
typedef struct {
    int           id;
    tcp_state_t   state;
    bool          in_use;
    bool          is_listener;
    ...
    /* Receive Buffer */
    uint8_t       rx_buf[TCP_RX_BUF_SIZE];
    size_t        rx_head;
    size_t        rx_tail;
    size_t        rx_len;

    /* Transmit Buffer */
    uint8_t       tx_buf[TCP_TX_BUF_SIZE];
    size_t        tx_len;
    ...
} tcp_conn_t;
```

### Buffer Enqueue & Dequeue Mechanics
- **Enqueue (on Packet Arrival)**:
  - When in-order data arrives (`seq_num == conn->rcv_nxt`), available space is checked (`TCP_RX_BUF_SIZE - conn->rx_len`).
  - Bytes are copied at `rx_tail` with modulo indexing `(rx_tail + 1) % TCP_RX_BUF_SIZE`.
  - `rcv_nxt` and `rcv_wnd` are atomically updated.
- **Dequeue (on `tcp64_recv`)**:
  - Bytes are retrieved starting from `rx_head` with modulo indexing.
  - `rx_len` decreases, freeing advertised receive window `rcv_wnd`.

## 3. Table Exhaustion & Safety Policy

When all 16 TCB slots are occupied:
- `tcp_alloc_conn_locked()` returns `NULL`.
- `tcp64_connect()` and `tcp64_listen()` return error code `-1`.
- Inbound SYNs to listening sockets that cannot allocate a child TCB emit an RFC 9293 RST or drop segment gracefully without kernel panic or heap memory leakage.
