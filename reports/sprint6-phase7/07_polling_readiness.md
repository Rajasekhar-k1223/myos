# ELSEA OS Sprint 6 Phase 7: Polling & Event Readiness (`poll`)

## 1. Specification

ELSEA OS implements synchronous event multiplexing via `SYS_POLL` (38) and `sys_poll()`:
```c
struct pollfd {
    int fd;         /* File / socket descriptor */
    short events;   /* Requested event mask */
    short revents;  /* Returned event mask */
};

int poll(struct pollfd *fds, nfds_t nfds, int timeout_ms);
```

## 2. Event Bitmasks

- `POLLIN` (`0x0001`): Data is ready to read without blocking.
  - TCP: Bytes in RX buffer (`tcp64_get_rx_len > 0`) or connection in `LISTEN` state with pending connection.
  - UDP: Datagram available in queue (`dgram_count > 0`).
- `POLLOUT` (`0x0004`): Writing will not block.
  - TCP: Connection in `TCP_STATE_ESTABLISHED` and TX buffer has space.
  - UDP: Always writable.
- `POLLERR` (`0x0008`): Error condition occurred.
- `POLLHUP` (`0x0010`): Peer has hung up / closed connection (`FIN_WAIT_2`, `TIME_WAIT`, `CLOSED`).
- `POLLNVAL` (`0x0020`): Invalid descriptor or slot not in use.

## 3. Multiplexing Implementation

- `socket64_poll(sock_id, events)` checks descriptor readiness in O(1) time without blocking.
- `sys_poll()` loops across the user-provided `fds` array (up to 32 entries):
  - Populates `revents` for each ready descriptor.
  - If one or more descriptors are ready, returns immediately with the count of ready descriptors.
  - If none are ready, pauses with `io_wait()` until readiness occurs or the specified timeout expires.
  - If `timeout_ms == 0`, checks status and returns immediately.
