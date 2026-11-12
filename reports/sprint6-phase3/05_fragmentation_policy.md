# ELSEA OS — Sprint 6 Phase 3: Report 05
# IPv4 Fragmentation Handling Policy & Security Rationale

## 1. Specification & Policy

RFC 791 defines provisions for IPv4 datagram fragmentation when a datagram exceeds the Maximum Transmission Unit (MTU) of an intermediate link.

In ELSEA OS Sprint 6 Phase 3, the kernel enforces the following strict policy:
1. **Outbound**: All generated packets must not exceed the standard 1500-byte Ethernet MTU. Transmissions with `payload_len > 1500 - 20` are rejected synchronously with `-1`.
2. **Inbound**: Only unfragmented IPv4 datagrams are accepted. Any datagram exhibiting:
   - More Fragments flag (`MF == 1`) in `flags_offset`, OR
   - Non-zero Fragment Offset (`offset > 0`) in `flags_offset`
   is immediately dropped without attempting reassembly, incrementing `rx_fragments_dropped`.

---

## 2. Security Rationale

IP fragmentation reassembly in operating system kernels represents one of the historically most vulnerable surfaces for memory corruption, denial-of-service, and firewall evasion:

1. **Rose Attack & Memory Exhaustion**: Malicious hosts send partial fragments without ever sending terminating fragments, causing reassembly queues to exhaust kernel heap memory.
2. **Teardrop & Overlapping Offset Vulnerabilities**: Crafting overlapping fragment offsets (`offset_1 + len_1 > offset_2`) caused buffer overruns in legacy Unix and Windows kernel implementations.
3. **Tiny Fragment Attacks**: Splitting Layer 4 headers (TCP ports or ICMP codes) across fragments to bypass packet filtering and validation.
4. **Path MTU Discovery (PMTUD)**: In modern Internet traffic (RFC 1191, RFC 4821), fragmentation is widely avoided by setting the Don't Fragment (`DF`) bit. Modern protocols and endpoints almost universally utilize Path MTU Discovery.

---

## 3. Implementation & In-Kernel Verification

In `src/arch/x86_64/net/ipv4_64.c`:
```c
uint16_t flags_offset = ntohs(hdr->flags_offset);
bool is_mf = ((flags_offset & IPV4_FLAG_MF) != 0);
uint16_t frag_offset = (flags_offset & IPV4_OFFSET_MASK);
if (is_mf || frag_offset != 0) {
    s_ip_stats.rx_fragments_dropped++;
    spinlock64_release_irqrestore(&s_ip_lock, flags);
    serial64_print("[IPV4] Dropped fragmented IPv4 packet (fragmentation unsupported)\n");
    return -1;
}
```

### 3.1 Verification Result
During boot (`ipv4_test()`, Subtest 4):
- Injected synthetic packet with `flags_offset` containing `0x2000` (`MF = 1`).
- The kernel successfully identified the fragment flag, safely dropped the packet, and incremented `rx_fragments_dropped` from 0 to 1 without fault or memory leak.
- Verdict: **PASS**.
