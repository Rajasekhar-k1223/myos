# ELSEA OS Sprint 6 Phase 7: Known Limitations & Future Work

## 1. Scope Boundary Adherence

As mandated by the Sprint 6 Phase 7 specification, the following higher-level capabilities were deliberately omitted from this phase:
- **HTTP / HTTPS / Web Client / TLS**: Application-level HTTP parsing and TLS encryption are reserved for future sprints.
- **Web Browser**: No GUI browser was introduced.
- **WebSocket Protocol**: Not implemented.
- **Wi-Fi / 802.11 Wireless Subsystems**: Not supported; only Ethernet (Intel 82540EM) is active.
- **GUI Network Manager**: Network management remains driven via shell utilities and kernel configuration.

## 2. Technical Limitations

1. **Descriptor Capacity**:
   - The socket subsystem supports a maximum of 32 simultaneous sockets (`SOCKET64_MAX = 32`). Suitable for an embedded desktop operating system, but will require dynamic scaling for high-concurrency server workloads.
2. **Interrupt Gate Syscall Polling**:
   - Because `int 0x80` is handled via an interrupt gate (clearing `IF`), system timer ticks do not advance during prolonged syscall execution. Timeouts rely on calibrated I/O delay loop guards. Future sprints will transition to hardware `SYSCALL`/`SYSRET` with task rescheduling capabilities inside long-running blocking operations.
3. **Single UDP Socket per Port**:
   - UDP demultiplexing currently maps incoming datagrams to the first matching socket bound to the destination port. Multicast and multi-listener unicast queues are not supported.

## 3. Recommendations for Sprint 6 Phase 8

1. Integrate application protocol engines (HTTP/1.1 client) on top of the validated BSD socket API.
2. Extend `libc` networking functions (`getaddrinfo`, `gethostbyname`).
3. Enhance desktop environment with live network status indicator widgets.
