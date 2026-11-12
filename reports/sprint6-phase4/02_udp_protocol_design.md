# Sprint 6 Phase 4: Native UDP Protocol Engine Design (RFC 768)

## 1. Architectural Overview

The native User Datagram Protocol (UDP) engine in ELSEA OS implements RFC 768. It provides a lightweight, connectionless, unreliable datagram service built directly on top of the IPv4 layer.

## 2. Header Layout & Data Structures

The 8-byte UDP header is defined in `src/arch/x86_64/net/udp64.h`:

```c
#pragma pack(push, 1)
typedef struct {
    uint16_t src_port;  /* Source port in network byte order */
    uint16_t dst_port;  /* Destination port in network byte order */
    uint16_t length;    /* Length of UDP header + payload in bytes */
    uint16_t checksum;  /* 16-bit one's complement checksum */
} udp_header_t;
#pragma pack(pop)
```

### 2.1 IPv4 Pseudo-Header Layout
RFC 768 requires computing the checksum over an IPv4 pseudo-header conceptually prepended to the UDP header:

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t  src_ip[4];     /* Source IP address */
    uint8_t  dst_ip[4];     /* Destination IP address */
    uint8_t  zero;          /* Fixed zero byte */
    uint8_t  protocol;      /* Protocol number: 17 (0x11) */
    uint16_t udp_length;     /* UDP length in network byte order */
} udp_pseudo_header_t;
#pragma pack(pop)
```

## 3. Endpoint Table Abstraction

To support multi-application multiplexing and internal protocol engines (e.g. DHCP client on port 68), ELSEA OS introduces a bounded static endpoint table:

```c
#define UDP_ENDPOINT_MAX 16

typedef enum {
    UDP_EP_STATE_FREE = 0,
    UDP_EP_STATE_BOUND
} udp_ep_state_t;

typedef void (*udp_rx_callback_t)(net_device_t* dev,
                                  const uint8_t src_ip[4], uint16_t src_port,
                                  const uint8_t dst_ip[4], uint16_t dst_port,
                                  const uint8_t* payload, size_t len);

typedef struct {
    udp_ep_state_t    state;
    uint16_t          local_port;
    udp_rx_callback_t rx_handler;
} udp_endpoint_t;
```

### 3.1 Endpoint Management API
- `udp_endpoint_t* udp64_bind(uint16_t port, udp_rx_callback_t rx_handler)`: Registers an endpoint handler for the specified UDP port.
- `int udp64_unbind(udp_endpoint_t* ep)`: Unregisters an active endpoint and marks the slot free.
- Concurrency is protected by `s_udp_lock` using `spinlock64_acquire_irqsave()`.
