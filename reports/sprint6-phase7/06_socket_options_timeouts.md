# ELSEA OS Sprint 6 Phase 7: Socket Options & Timeout Architecture

## 1. Socket Options (`getsockopt` / `setsockopt`)

ELSEA OS supports the core POSIX socket-level options (`SOL_SOCKET = 1`):

| Option Name | Value | Purpose | Default |
|-------------|-------|---------|---------|
| `SO_REUSEADDR` | 2 | Allows rebinding local address/port in TIME_WAIT | 0 (Disabled) |
| `SO_ERROR` | 4 | Queries and clears pending socket error code | 0 |
| `SO_RCVBUF` | 8 | Receive buffer size in bytes | 4096 |
| `SO_SNDBUF` | 7 | Send buffer size in bytes | 4096 |
| `SO_RCVTIMEO` | 20 | Receive timeout (`struct timeval`) | 0 (Infinite) |
| `SO_SNDTIMEO` | 21 | Send timeout (`struct timeval`) | 0 (Infinite) |

## 2. Timeout Architecture & Interrupt Gate Handling

In ELSEA OS x86-64 Long Mode, system calls are invoked via software interrupt `int 0x80`. The interrupt gate descriptor in the IDT has type `0xEE`, which automatically clears the Interrupt Flag (`IF`) in `EFLAGS` on entry.

Consequently, while executing inside kernel system call handlers:
- Hardware timer interrupts (IRQ 0 / LAPIC Timer) do not fire.
- `scheduler64_get_ticks()` does not advance within a single syscall turn.

To guarantee bounded blocking without depending strictly on timer interrupts:
1. Syscall loops employ a dual-condition timeout:
   - System tick comparison: `scheduler64_get_ticks() >= deadline_ticks`
   - Calibrated I/O loop guard: `loop_guard++ > (timeout_ms * 500)` using `io_wait()` (reading unused port `0x80`).
2. When the timeout expires, the blocking call safely returns `-EAGAIN` or `-ETIMEDOUT`.
3. If non-blocking mode is set (`O_NONBLOCK` or `s->nonblocking = 1`), the loop returns immediately without delay.
