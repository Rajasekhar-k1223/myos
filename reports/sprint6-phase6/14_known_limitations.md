# ELSEA OS – Sprint 6 Phase 6: Report 14
# Known Limitations & Sprint 6 Phase 7 Roadmap

## 1. Known Limitations in Phase 6

While the TCP protocol engine fully satisfies RFC 9293 functional requirements for active open, passive open, flow control, and reliable transmission, the following scope boundaries and limitations apply to Phase 6:

1. **Maximum Concurrent Connections**:
   - The TCB pool is statically bounded to 16 simultaneous connections. While optimal for embedded and microkernel workloads, high-concurrency server workloads will require dynamic TCB scaling or slab allocators in future phases.
2. **Window Scaling (RFC 7323)**:
   - Window scaling option (`TCP_OPT_WSCALE`) is not negotiated; receive window is bounded to 4096 bytes (the size of the circular ring buffer).
3. **Selective Acknowledgment (SACK, RFC 2018)**:
   - Out-of-order packets trigger duplicate ACKs, but SACK blocks are not negotiated in this phase. Reassembly falls back on cumulative ACK retransmission.
4. **Congestion Control Algorithms**:
   - Traditional Reno/CUBIC congestion control (slow start, congestion avoidance, fast recovery) is not yet active. Flow control is governed by advertised receive windows and RTO timers.
5. **BSD Socket Layer Integration**:
   - The engine provides internal C APIs (`tcp64_connect`, `tcp64_send`, etc.). The standard BSD socket POSIX interface (`socket`, `bind`, `listen`, `accept`, `send`, `recv`) is planned for Sprint 6 Phase 7.

## 2. Sprint 6 Phase 7 Roadmap

Sprint 6 Phase 7 will build on Phase 6 to deliver:
- **BSD Socket API**: Implementation of standard POSIX socket abstractions and file descriptor integration (`sys_socket`, `sys_connect`, `sys_send`, `sys_recv`).
- **Userspace Networking Integration**: Exposing socket syscalls to Ring 3 ELF binaries via `int 0x80` or `syscall` instruction.
- **Enhanced Diagnostic Utilities**: `curl`/`wget`-style HTTP client CLI utility in userspace.
- **TLS/HTTPS Groundwork**: Integration with cryptographic acceleration for secure transport.
