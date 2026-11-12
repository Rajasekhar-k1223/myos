# Sprint 6 Phase 4: UDP Packet Processing & RFC 768 Validation

## 1. Transmission Pipeline

When an upper layer or kernel service calls `udp64_send()`:
1. **Bounds Validation**: Checks if payload length exceeds `UDP_MAX_PAYLOAD` (1472 bytes for 1500 MTU).
2. **Header Assembly**: Formats `src_port`, `dst_port`, and total `length` (`sizeof(udp_header_t) + payload_len`) into big-endian network format (`htons`).
3. **Payload Copy**: Concatenates header and data into a contiguous buffer.
4. **Checksum Calculation**:
   - Constructs `udp_pseudo_header_t` with `src_ip`, `dst_ip`, `protocol = 17`, and `udp_length`.
   - Computes 16-bit one's complement sum across pseudo-header, zeroed UDP header, and payload.
   - If the folded one's complement is `0x0000`, substitutes `0xFFFF` per RFC 768 ("If the computed checksum is zero, it is transmitted as all ones").
5. **Dispatch**: Transmits datagram via `ipv4_send_ex()`.

## 2. Reception Pipeline & RFC 768 Compliance

Incoming UDP datagrams are dispatched from `ipv4_receive()` to `udp64_receive()`:
1. **Length Verification**:
   - Rejects packets shorter than `sizeof(udp_header_t)` (8 bytes), incrementing `rx_bad_length`.
   - Rejects packets where `hdr->length` exceeds the received buffer length, incrementing `rx_bad_length`.
2. **Checksum Verification**:
   - **RFC 768 Zero Checksum Rule**: An incoming checksum field of `0x0000` indicates that the sender generated no checksum; the packet is accepted immediately without verification.
   - **Non-zero Checksum**: Accumulates 16-bit words across the pseudo-header and the received datagram (including the incoming checksum field). The sum must fold to `0xFFFF` (complement `0x0000`). If invalid, the packet is safely dropped and `rx_bad_checksum` is incremented.
3. **Port Demultiplexing**:
   - Converts `dst_port` to host byte order (`ntohs`).
   - Scans the `s_endpoints` table for an active binding.
   - If a matching handler is found, invokes the callback with parsed IP endpoints and payload slice.
   - If no endpoint matches, increments `rx_no_port` and safely discards the packet.

## 3. Observability & Counters
The UDP engine maintains comprehensive statistics in `udp_stats_t`:
- `tx_packets`, `tx_bytes`, `tx_dropped`
- `rx_packets`, `rx_bytes`
- `rx_bad_checksum`, `rx_bad_length`, `rx_no_port`
