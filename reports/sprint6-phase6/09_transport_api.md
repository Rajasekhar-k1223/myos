# ELSEA OS – Sprint 6 Phase 6: Report 09
# Internal Transport API & Application Interface

## 1. Transport API Function Signatures

ELSEA OS defines a clean, non-blocking / bounded transport API in `src/arch/x86_64/net/tcp64.h`:

```c
/* Initialization & Diagnostic */
void        tcp64_init(void);
void        tcp64_print_stats(void);
void        tcp64_test(void);
tcp_state_t tcp64_get_state(int conn_id);

/* Active Connection Management */
int         tcp64_connect(const uint8_t remote_ip[4], uint16_t remote_port, uint16_t local_port);

/* Passive Connection Management */
int         tcp64_listen(uint16_t local_port, int backlog);
int         tcp64_accept(int listener_id);

/* Data Transfer */
int         tcp64_send(int conn_id, const void* data, size_t len);
int         tcp64_recv(int conn_id, void* buf, size_t max_len);

/* Termination */
int         tcp64_close(int conn_id);
int         tcp64_abort(int conn_id);
```

## 2. API Contract & Semantics

### `tcp64_connect()`
- Allocates a TCB slot, assigns ephemeral port if `local_port == 0` (range 49152..65535).
- Generates clock-tick ISN, sends SYN segment with MSS option (1460 bytes).
- Enters synchronous polling loop up to timeout (500 ms default).
- Returns positive integer `conn_id` on transition to `TCP_STATE_ESTABLISHED`, or `-1` on timeout/RST.

### `tcp64_listen()`
- Binds a TCB slot in `TCP_STATE_LISTEN` on specified `local_port`.
- Sets `is_listener = true` and records maximum backlog.
- Returns listener handle `conn_id >= 0` or `-1` if port already in use or table full.

### `tcp64_accept()`
- Scans TCB pool for child connections whose `local_port == listener->local_port` and `state == TCP_STATE_ESTABLISHED`.
- Returns child `conn_id` or `-1` if no incoming connection is pending.

### `tcp64_send()`
- Stays bounded by remote receive window (`snd_wnd`) and MSS (`1460`).
- Copies payload into TCB `tx_buf` and dispatches segment via `ipv4_send()`.
- Updates `snd_nxt`, activates retransmission timer, returns count of bytes queued.

### `tcp64_recv()`
- Extracts up to `max_len` bytes from circular `rx_buf`.
- Advances `rx_head`, decrements `rx_len`, updates advertised `rcv_wnd`.
- Returns bytes read, or 0 if buffer empty and state active, or `-1` on closed connection.

### `tcp64_close()` and `tcp64_abort()`
- `tcp64_close()` initiates orderly FIN handshake.
- `tcp64_abort()` immediately transmits RST, halts timers, and frees the TCB slot.
