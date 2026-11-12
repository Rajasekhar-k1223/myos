# ELSEA OS Sprint 6 Phase 7: TCP Socket Integration & Stream Transport

## 1. TCP Control Block (TCB) Binding

When a stream socket (`SOCK_STREAM`, `IPPROTO_TCP`) is created, its `tcb_idx` is initially set to `-1`. Binding or connecting assigns and synchronizes a TCB from `src/arch/x86_64/net/tcp64.c`.

### 1.1 `socket64_bind()`
- Verifies that the address family is `AF_INET`.
- Validates local port availability or checks `SO_REUSEADDR`.
- If the socket does not already have an allocated TCB, `tcp64_allocate()` is invoked to secure one.
- Sets local port on the TCB.

### 1.2 `socket64_connect()`
- If unallocated, allocates a TCB and binds an ephemeral port (in range 49152..65535).
- Sets `s->remote_ip` and `s->remote_port`.
- Calls `tcp64_connect(tcb_idx, remote_ip, remote_port)`.
- Enters connection waiting loop:
  - If `s->nonblocking` is enabled, immediately returns `-EINPROGRESS`.
  - In blocking mode, polls `tcp64_poll()` while checking TCB state.
  - Transitions to `SS_CONNECTED` when state reaches `TCP_STATE_ESTABLISHED`.
  - Times out after `s->sndtimeo_ms` (or 10,000 ms default), returning `-ETIMEDOUT`.

### 1.3 `socket64_listen()` and `socket64_accept()`
- `listen()` calls `tcp64_listen(tcb_idx)` to place the TCB in `TCP_STATE_LISTEN`.
- `accept()` waits until an incoming connection enters `TCP_STATE_ESTABLISHED`.
- Allocates a new child socket descriptor for the accepted connection and returns the new descriptor to user space.

## 2. Stream Data Transmission & Reception

### 2.1 `socket64_send()`
- Slices user payloads into segments up to the TCP Maximum Segment Size (MSS = 1460 bytes).
- Queues data into `tcp64_send()`.
- Increments `bytes_sent` and `packets_sent` statistics.

### 2.2 `socket64_recv()`
- Blocks until data is available in the TCB reception ring buffer or timeout expires.
- Reads up to `len` bytes using `tcp64_recv()`.
- Returns bytes read, or 0 on graceful remote peer termination (`EOF`).

## 3. Graceful Termination & Shutdown

- `socket64_shutdown()` supports `SHUT_RD` (0), `SHUT_WR` (1), and `SHUT_RDWR` (2).
- Calling `shutdown(SHUT_WR)` triggers `tcp64_close(tcb_idx)`, transmitting a `FIN` segment while remaining open for inbound stream data.
