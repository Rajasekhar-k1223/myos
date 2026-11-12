# Sprint 6 Phase 4: DHCPv4 Client Architecture (RFC 2131 / RFC 2132)

## 1. Subsystem Architecture

The Dynamic Host Configuration Protocol (DHCPv4) client operates as a native kernel networking service that binds to UDP port 68 (client) and communicates with DHCP servers on UDP port 67 (server).

## 2. Packet Format & BOOTP Compatibility

The packet structure complies strictly with RFC 2131 Section 2:

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t  op;              /* Message op code: 1 = BOOTREQUEST, 2 = BOOTREPLY */
    uint8_t  htype;           /* Hardware address type: 1 = 10Mb Ethernet */
    uint8_t  hlen;            /* Hardware address length: 6 octets */
    uint8_t  hops;            /* Client hops: 0 */
    uint32_t xid;             /* Transaction ID (network byte order) */
    uint16_t secs;            /* Seconds elapsed since process started */
    uint16_t flags;           /* Flags: 0x8000 (Broadcast) */
    uint8_t  ciaddr[4];       /* Client IP address (for renewals) */
    uint8_t  yiaddr[4];       /* 'Your' (client) IP address assigned by server */
    uint8_t  siaddr[4];       /* Next server IP address */
    uint8_t  giaddr[4];       /* Relay agent IP address */
    uint8_t  chaddr[16];      /* Client hardware address (Ethernet MAC in first 6 bytes) */
    uint8_t  sname[64];       /* Optional server host name */
    uint8_t  file[128];       /* Boot file name */
    uint8_t  magic_cookie[4]; /* Standard vendor cookie: 0x63, 0x82, 0x53, 0x63 */
    uint8_t  options[308];    /* RFC 2132 variable-length options */
} dhcp_packet_t;
#pragma pack(pop)
```

## 3. RFC 2132 Options Engine

The client includes a robust option parser and generator supporting:
- **Option 53 (Message Type)**: Discover (1), Offer (2), Request (3), Decline (4), ACK (5), NAK (6), Release (7).
- **Option 1 (Subnet Mask)**: 4-byte network mask.
- **Option 3 (Router)**: Default IPv4 gateway router.
- **Option 6 (Domain Name Server)**: Up to 2 primary and secondary DNS server addresses.
- **Option 50 (Requested IP Address)**: Client preference during Request phase.
- **Option 51 (IP Address Lease Time)**: 32-bit lease duration in seconds.
- **Option 54 (Server Identifier)**: Server IP managing the transaction.
- **Option 55 (Parameter Request List)**: Requests options 1, 3, and 6.
- **Option 255 (End)**: Option stream terminator.
- **Option 0 (Pad)**: Single-byte alignment padding.

RFC 2131 enforces that DHCP packets sent over BOOTP must be padded to a minimum of 300 bytes. The client guarantees this padding on all emitted packets.
