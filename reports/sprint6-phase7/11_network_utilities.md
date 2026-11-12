# ELSEA OS Sprint 6 Phase 7: Native Network Utilities & User-Space Shell Integration

## 1. Network Utilities Overview

Five standalone user-space ELF binaries were developed and bundled into `initrd64.tar`:

### 1.1 `tcpclient.elf` (`src/user64/tcpclient.c`)
- Connects to remote TCP server by IP address and port.
- Transmits HTTP GET request or user payload.
- Receives response using `sys_recv()` or `sys_read()`.
- Closes connection gracefully.

### 1.2 `tcpserver.elf` (`src/user64/tcpserver.c`)
- Binds to specified local TCP port.
- Enters `sys_listen()`.
- Accepts incoming client connections via `sys_accept()`.
- Echoes received payload back to client and closes session.

### 1.3 `udpclient.elf` (`src/user64/udpclient.c`)
- Creates datagram socket (`SOCK_DGRAM`).
- Transmits datagrams using `sys_sendto()`.
- Awaits reply with timeout via `sys_recvfrom()`.

### 1.4 `udpserver.elf` (`src/user64/udpserver.c`)
- Binds to specified UDP port.
- Receives inbound datagrams and logs source address/port.
- Echoes datagram back to sender via `sys_sendto()`.

### 1.5 `test_socket64.elf` (`src/user64/test_socket64.c`)
- Automated user-space regression test suite.
- Exercises all 15 network system calls from Ring 3.
- Tests TCP socket creation, options, UDP loopback communication, timeout expiration, and descriptor close.
- Reports 100% test pass rate with exit code 0.

## 2. Interactive Shell Integration (`sh64.c`)

The native shell `sh64` integrates socket diagnostics and command execution:
- `netstat`: Displays socket descriptor table status, local/remote IPs and ports, state, and byte counts.
- `tcpclient <ip> <port> [msg]`: Interactive TCP client.
- `tcpserver <port>`: Spawns TCP echo server.
- `udpclient <ip> <port> [msg]`: Interactive UDP client.
- `udpserver <port>`: Spawns UDP receiver.
