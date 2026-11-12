# ELSEA OS Sprint 6 Phase 7: Socket Architecture & Design Specification

## 1. Architectural Philosophy

The ELSEA OS Socket Subsystem provides an ergonomic, BSD/POSIX-inspired application network abstraction layer for x86-64 Long Mode. Rather than exposing internal protocol control blocks or network interface buffers directly to user tasks, the socket subsystem wraps transport endpoints into abstract handles managed securely in kernel space.

```
+-----------------------------------------------------------+
|                      User Applications                    |
|   (tcpclient.elf, tcpserver.elf, udpclient.elf, sh64)     |
+-----------------------------------------------------------+
                             |
             Standard C Library / libelsea64
         socket(), bind(), connect(), listen(), ...
                             |
              Syscall Gateway (INT 0x80 / 24-38)
+-----------------------------------------------------------+
|                     Kernel Space                          |
|                                                           |
|  +-----------------------------------------------------+  |
|  |             Socket Descriptor Table                 |  |
|  |       (32 bounded sockets, ownership, options)      |  |
|  +-----------------------------------------------------+  |
|               |                               |           |
|               v                               v           |
|        TCP Subsystem                    UDP Subsystem     |
|     (RFC 9293 Engine)               (Datagram Queues)     |
|               \                               /           |
|                v                             v            |
|              IPv4 Layer & Packet Demultiplexer            |
|                              |                            |
|             Ethernet Layer 2 & ARP Subsystem              |
|                              |                            |
|                 Intel e1000 Gigabit Driver                |
+-----------------------------------------------------------+
```

## 2. Supported Domains, Types, and Protocols

- **Address Families / Domains**:
  - `AF_INET` (2): IPv4 Internet protocols.
  - `AF_UNSPEC` (0): Wildcard / unspecified.
- **Socket Types**:
  - `SOCK_STREAM` (1): Sequenced, reliable, two-way connection-based byte streams (mapped to TCP).
  - `SOCK_DGRAM` (2): Connectionless, unreliable messages of a fixed maximum length (mapped to UDP).
- **Protocols**:
  - `IPPROTO_IP` (0): Default IP protocol.
  - `IPPROTO_TCP` (6): Transmission Control Protocol.
  - `IPPROTO_UDP` (17): User Datagram Protocol.

## 3. Data Structure Definition (`socket64_t`)

Defined in `src/arch/x86_64/net/socket64.h`:
```c
typedef struct socket64 {
    int in_use;
    int id;                   /* 0 .. SOCKET64_MAX - 1 */
    int domain;               /* AF_INET */
    int type;                 /* SOCK_STREAM or SOCK_DGRAM */
    int protocol;             /* IPPROTO_TCP or IPPROTO_UDP */
    int state;                /* SS_UNCONNECTED, SS_CONNECTING, SS_CONNECTED, SS_DISCONNECTING */
    
    uint32_t local_ip;
    uint16_t local_port;
    uint32_t remote_ip;
    uint16_t remote_port;
    
    int tcb_idx;              /* Mapped TCP Control Block index (-1 if unused) */
    
    /* UDP datagram queue */
    socket64_dgram_t dgram_queue[SOCKET64_MAX_DGRAM_QUEUE];
    int dgram_head;
    int dgram_tail;
    int dgram_count;
    
    /* Socket options */
    int reuseaddr;
    int nonblocking;
    int rcvbuf_size;
    int sndbuf_size;
    uint32_t rcvtimeo_ms;
    uint32_t sndtimeo_ms;
    int last_error;
    
    /* Process ownership */
    uint32_t owner_pid;
    
    /* Synchronisation */
    spinlock64_t lock;
} socket64_t;
```
