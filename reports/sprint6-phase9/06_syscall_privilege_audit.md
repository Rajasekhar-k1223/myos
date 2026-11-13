# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Document 06: Syscall & Privilege Security Audit

### 1. Networking Syscall Catalog & Privilege Matrix
The x86-64 kernel provides the following network-related system calls:

| Syscall Number | Name | Parameter Structs | Privilege Required | Purpose |
| :---: | :--- | :--- | :---: | :--- |
| **24** | `SYS_SOCKET` | `domain, type, protocol` | Unprivileged | Create communication endpoint |
| **25** | `SYS_BIND` | `fd, sockaddr*, addrlen` | Unprivileged | Bind address to socket |
| **26** | `SYS_CONNECT` | `fd, sockaddr*, addrlen` | Unprivileged | Initiate TCP/UDP connection |
| **27** | `SYS_LISTEN` | `fd, backlog` | Unprivileged | Set socket to listening mode |
| **28** | `SYS_ACCEPT` | `fd, sockaddr*, addrlen*` | Unprivileged | Accept incoming TCP connection |
| **29** | `SYS_SEND` | `fd, buf*, len, flags` | Unprivileged | Transmit data on socket |
| **30** | `SYS_RECV` | `fd, buf*, len, flags` | Unprivileged | Receive data from socket |
| **31** | `SYS_SENDTO` | `fd, buf*, len, flags, sockaddr*, addrlen` | Unprivileged | Send datagram to destination |
| **32** | `SYS_RECVFROM` | `fd, buf*, len, flags, sockaddr*, addrlen*` | Unprivileged | Receive datagram with sender address |
| **33** | `SYS_SHUTDOWN` | `fd, how` | Unprivileged | Shut down transmit/receive halves |
| **34** | `SYS_SETSOCKOPT` | `fd, level, optname, optval*, optlen` | Unprivileged | Configure socket options |
| **35** | `SYS_GETSOCKOPT` | `fd, level, optname, optval*, optlen*` | Unprivileged | Read socket options |
| **36** | `SYS_GETSOCKNAME` | `fd, sockaddr*, addrlen*` | Unprivileged | Query local endpoint address |
| **37** | `SYS_GETPEERNAME` | `fd, sockaddr*, addrlen*` | Unprivileged | Query remote endpoint address |
| **38** | `SYS_POLL` | `pollfd*, nfds, timeout_ms` | Unprivileged | Multiplex I/O readiness |
| **39** | `SYS_NET_INFO` | `ifname*, net_info*` | Unprivileged (Read-Only) | Retrieve interface status & telemetry |
| **40** | `SYS_NET_CONFIG` | `net_config*` | **Root Only (UID 0)** | Reconfigure interface IP/Mask/GW/DNS |
| **41** | `SYS_NET_PING` | `net_ping_req*` | Unprivileged | In-kernel ICMP echo diagnostic probe |
| **42** | `SYS_NET_DNS_LOOKUP` | `net_dns_req*` | Unprivileged | Hostname DNS resolution diagnostic |
| **43** | `SYS_NET_CONNS` | `net_conn_info*, max` | Unprivileged (Telemetry) | Enumerate active kernel connections |
| **44** | `SYS_NET_DHCP_RENEW`| `ifname*` | **Root Only (UID 0)** | Initiate dynamic DHCP lease renewal |
| **45** | `SYS_SETUID` | `uid` | **Root Only (UID 0)** | Switch user context (or set own UID) |
| **46** | `SYS_GETUID` | *none* | Unprivileged | Return current process UID |

### 2. Privilege Validation Checks
1. **Administrative Syscalls**:
   - `SYS_NET_CONFIG` and `SYS_NET_DHCP_RENEW` strictly verify `cur && cur->uid == 0`.
   - If an unprivileged user (`cur->uid != 0`) invokes these calls, execution aborts immediately with return code `-EPERM` (-1).
   - Privilege verification occurs before any interface lookup or memory parsing, preventing side-channel leaks.

2. **Pointer Boundaries & Information Disclosure Defense**:
   - Every pointer passed from Ring 3 is validated via `copy_from_user64` or `copy_to_user64`.
   - Any pointer targeting kernel address space (`>= 0xFFFF800000000000ULL`) or null page (`< 0x1000`) is rejected with `-EFAULT` (-14).
   - All kernel data structures copied to user space (e.g. `net_info_t`, `net_conn_info_t`, `sockaddr_in`) are sanitized with `memset(..., 0, ...)` before population to prevent disclosure of uninitialized kernel stack or heap memory.
