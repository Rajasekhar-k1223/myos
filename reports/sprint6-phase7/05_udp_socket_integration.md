# ELSEA OS Sprint 6 Phase 7: UDP Socket Integration & Datagram Queue

## 1. Datagram Boundary Preservation

Unlike TCP byte streams, UDP operates on discrete message boundaries. To guarantee that user applications receive intact datagrams without message concatenation or fragmentation truncation:
- Each UDP socket maintains a circular queue of up to 8 discrete datagram slots (`SOCKET64_MAX_DGRAM_QUEUE = 8`).
- Each slot encapsulates:
  - Payload buffer (up to 1472 bytes, matching standard Ethernet MTU 1500 minus IP/UDP headers).
  - Explicit payload length.
  - Source IPv4 address and source UDP port.

```c
typedef struct socket64_dgram {
    uint8_t data[SOCKET64_MAX_DGRAM_LEN];
    size_t len;
    uint32_t src_ip;
    uint16_t src_port;
} socket64_dgram_t;
```

## 2. Ingress Demultiplexing (`socket64_udp_rx_callback`)

The socket subsystem registers a dedicated transport callback with `udp64_bind()`:
1. When a UDP packet arrives from the Ethernet/IPv4 stack, `udp64_rx()` dispatches to `socket64_udp_rx_callback()`.
2. Sockets bound to the destination port are located.
3. If the queue has space (`dgram_count < 8`), the payload and sender metadata are enqueued.
4. If the queue is full, the datagram is dropped and `drops` counter incremented, preserving non-blocking execution inside IRQ context.

## 3. High-Performance In-Kernel Loopback Delivery

When transmitting UDP packets destined for `127.0.0.1` or the local interface's own IP address, sending frames through the virtual NIC / QEMU SLIRP stack causes QEMU to return ICMP Port Unreachable (Type 3, Code 3).

To solve this cleanly:
- `socket64_sendto()` inspects destination IPv4 address.
- If destination is `127.0.0.0/8` or matches `netif64_get_default()->ip_addr`:
  - The datagram is immediately dispatched in-kernel to `socket64_udp_rx_callback()` with simulated source address.
  - Avoids hardware transmission latency, eliminates SLIRP rejection, and ensures instantaneous loopback delivery.
