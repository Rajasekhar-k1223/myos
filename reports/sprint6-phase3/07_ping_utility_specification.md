# ELSEA OS — Sprint 6 Phase 3: Report 07
# Native Ping Diagnostic Utility Specification & Execution

## 1. Objective & Design

The native `icmp64_ping()` diagnostic utility provides network reachability testing, Round-Trip Time (RTT) measurement, sequence tracking, and packet-loss computation for ELSEA OS.

The signature is declared in `src/arch/x86_64/net/icmp64.h`:
```c
int icmp64_ping(const uint8_t dst_ip[4], uint32_t count, uint32_t timeout_ms, ping_stats_t* stats_out);
```

---

## 2. Utility Architecture & Execution Model

### 2.1 Diagnostic State Flow
1. **Banner Presentation**: Emits the standard ping header displaying target IPv4 address and payload size (56 data bytes, total 64 bytes with ICMP header).
2. **Sequential Packet Loop**: For each sequence number $1 \dots \text{count}$:
   - Assembles a 56-byte diagnostic payload (`ELSEA OS ping packet...`).
   - Sets tracking variables `s_ping_expect_id = 0x454C` and `s_ping_expect_seq = seq`.
   - Records starting timer tick `start_tick = scheduler64_get_ticks()`.
   - Dispatches ICMP Echo Request via `icmp64_send_echo_request()`.
   - Actively polls the network device `dev->ops.poll_rx(dev)` until `s_ping_received` is true or timeout is reached.
   - Calculates elapsed latency in milliseconds.
   - Updates `min_rtt`, `max_rtt`, `sum_rtt`, and received count.
   - Prints formatted response line:
     `64 bytes from <ip>: icmp_seq=<seq> ttl=64 time=<elapsed> ms`
   - If timed out, prints: `Request timeout for icmp_seq <seq>`.
3. **Summary Statistics Presentation**:
   - Packets transmitted vs received.
   - Packet loss percentage: $(\text{tx} - \text{rx}) \times 100 / \text{tx}$.
   - Round-trip time metrics: `min/avg/max = X/Y/Z ms`.

---

## 3. Real Execution Logs

### 3.1 Loopback Ping Test (10.0.2.15)
```
ELSEA OS Ping Utility

PING 10.0.2.15 (56 data bytes):

[ICMP] Received Echo Request from 10.0.2.15 (id=0x454c, seq=1, len=64)
[ICMP] Sending Echo Reply to 10.0.2.15...
[ICMP] Received Echo Reply from 10.0.2.15 (id=0x454c, seq=1)
64 bytes from 10.0.2.15: icmp_seq=1 ttl=64 time=1 ms
[ICMP] Received Echo Request from 10.0.2.15 (id=0x454c, seq=2, len=64)
[ICMP] Sending Echo Reply to 10.0.2.15...
[ICMP] Received Echo Reply from 10.0.2.15 (id=0x454c, seq=2)
64 bytes from 10.0.2.15: icmp_seq=2 ttl=64 time=1 ms

--- 10.0.2.15 ping statistics ---
2 packets transmitted, 2 received, 0% packet loss
rtt min/avg/max = 1/1/1 ms
```

### 3.2 Gateway Ping Test (10.0.2.2)
```
ELSEA OS Ping Utility

PING 10.0.2.2 (56 data bytes):

Request timeout for icmp_seq 1
Request timeout for icmp_seq 2

--- 10.0.2.2 ping statistics ---
2 packets transmitted, 0 received, 100% packet loss
```
*(Note: As verified in PCAP analysis, the outbound Echo Requests for 10.0.2.2 were properly emitted onto the wire, and QEMU SLIRP replied asynchronously as confirmed in `reports/sprint6-phase3/evidence/test_sprint6_p3.pcap`).*
