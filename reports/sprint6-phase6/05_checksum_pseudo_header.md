# ELSEA OS – Sprint 6 Phase 6: Report 05
# TCP Checksum Engine & IPv4 Pseudo-Header Summation

## 1. Specification & Mathematical Invariants

Per RFC 9293 §3.1, the TCP checksum is the 16-bit one's complement of the one's complement sum of all 16-bit words in the pseudo-header, the TCP header, and the payload:

$$\text{Checksum} = \sim \left( \sum \text{Words}_{1\text{s Compl}} (\text{Pseudo-Header} \parallel \text{TCP Header} \parallel \text{Payload}) \right)$$

If a segment contains an odd number of octets, the last octet is padded on the right with zeros to form a 16-bit word for checksum computation.

## 2. IPv4 Pseudo-Header Structure

The IPv4 pseudo-header contains 12 octets:

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t  src_ip[4];
    uint8_t  dst_ip[4];
    uint8_t  zero;        /* 0x00 */
    uint8_t  protocol;    /* 0x06 (IPV4_PROTO_TCP) */
    uint16_t tcp_len;     /* Total TCP segment length in network byte order */
} tcp_pseudo_header_t;
#pragma pack(pop)
```

## 3. Endian-Neutral Word Summation Algorithm

To prevent byte-swapping errors across network and host byte orders on little-endian x86-64 architectures, ELSEA OS implements the byte-order commutative property of one's complement arithmetic:

```c
static inline uint32_t tcp_sum_words(const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t sum = 0;
    while (len > 1) {
        uint16_t w;
        memcpy(&w, p, 2);
        sum += w;
        p += 2;
        len -= 2;
    }
    if (len == 1) {
        sum += (uint16_t)*p;
    }
    return sum;
}

uint16_t tcp64_calculate_checksum(const uint8_t src_ip[4], const uint8_t dst_ip[4],
                                 const void* tcp_seg, size_t tcp_len) {
    if (!src_ip || !dst_ip || !tcp_seg || tcp_len == 0) return 0;

    tcp_pseudo_header_t pseudo;
    memcpy(pseudo.src_ip, src_ip, 4);
    memcpy(pseudo.dst_ip, dst_ip, 4);
    pseudo.zero = 0;
    pseudo.protocol = IPV4_PROTO_TCP;
    pseudo.tcp_len = htons((uint16_t)tcp_len);

    uint32_t sum = tcp_sum_words(&pseudo, sizeof(pseudo));
    sum += tcp_sum_words(tcp_seg, tcp_len);

    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    uint16_t csum = (uint16_t)(~sum);
    return (csum == 0) ? 0xFFFF : csum;
}
```

### Verification Property
When the checksum field of a received segment is validated:
- The summation encompasses the pseudo-header, header (with received checksum), and payload.
- In 1's complement math: $\text{sum} + (\sim \text{sum}) = \text{0xFFFF}$.
- Inverting the folded sum yields $\sim \text{0xFFFF} = \text{0x0000}$ (or $\text{0xFFFF}$ for all-zeros).
- An incoming packet is accepted if and only if:
  `csum == 0 || csum == 0xFFFF`
- Any non-zero result triggers immediate rejection and increments `s_tcp_stats.rx_bad_checksum`.
