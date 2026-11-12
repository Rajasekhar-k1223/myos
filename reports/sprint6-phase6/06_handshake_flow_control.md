# ELSEA OS – Sprint 6 Phase 6: Report 06
# Three-Way Handshake, Sequence Arithmetic & Flow Control

## 1. Sequence Number Modulo $2^{32}$ Arithmetic

TCP sequence numbers wrap modulo $2^{32}$. Comparisons must use signed difference arithmetic to properly handle wraparound across the boundary $2^{32}-1 \rightarrow 0$:

```c
#define SEQ_LT(a, b)           ((int32_t)((a) - (b)) < 0)
#define SEQ_LEQ(a, b)          ((int32_t)((a) - (b)) <= 0)
#define SEQ_GT(a, b)           ((int32_t)((a) - (b)) > 0)
#define SEQ_GEQ(a, b)          ((int32_t)((a) - (b)) >= 0)
```

Example verified in Subtest 8:
`s_a = 0xFFFFFFFF`, `s_b = 0x00000005`.
$\text{Delta} = (s_a - s_b) = \text{0xFFFFFFFA} \equiv -6 \text{ (signed 32-bit)}$.
`SEQ_LT(s_a, s_b)` evaluates to `true` ($-6 < 0$).

## 2. Initial Sequence Number (ISN) Generation

To mitigate TCP sequence prediction attacks and cross-connection confusion, ELSEA OS combines a monotonic 100 Hz hardware clock tick with the connection 4-tuple and an architecture secret:

```c
static uint32_t tcp_generate_isn(uint16_t lport, uint16_t rport) {
    uint64_t ticks = scheduler64_get_ticks();
    return (uint32_t)(ticks * 250000 + ((uint32_t)lport << 16) + rport + 0x454c5341);
}
```

## 3. Options Negotiation & Maximum Segment Size (MSS)

During connection handshake:
- In active open (`tcp64_connect`), ELSEA OS advertises Maximum Segment Size option (`Kind=2, Length=4, Value=1460`):
  `uint8_t mss_opt[4] = {TCP_OPT_MSS, 4, 0x05, 0xB4};`
- In inbound packets, `tcp64_receive()` parses options and extracts remote MSS:
  `child->remote_mss = ((uint16_t)opt[o + 2] << 8) | opt[o + 3];`
- The transmission engine bounds outbound payload to `min(local_mss, remote_mss)` to prevent IP-level fragmentation.

## 4. Sliding Window Flow Control

Each TCB tracks flow control variables per RFC 9293 §3.3.1:
- `snd_una`: Sequence number of oldest unacknowledged byte.
- `snd_nxt`: Next sequence number to be sent.
- `snd_wnd`: Remote receiver's advertised window size.
- `rcv_nxt`: Next expected incoming sequence number.
- `rcv_wnd`: Local advertised receive window ($4096 - \text{rx\_len}$).

### Zero-Window Detection & Probing
- When remote host advertises `window_size == 0`, `snd_wnd` is updated to 0.
- Outbound transmissions are halted to prevent dropped packets.
- The transmission engine tracks zero-window status and increments `s_tcp_stats.zero_window_probes`.
- When the remote host sends an ACK with a non-zero window, normal transmission resumes immediately.
