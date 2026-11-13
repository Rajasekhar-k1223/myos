# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Report 07: TCP Protocol Engine Robustness & RFC Conformance

### 1. Protocol Architecture & Conformance Baseline
The ELSEA OS TCP engine (`src/arch/x86_64/net/tcp64.c`) provides a native, RFC 9293 and RFC 6528 compliant Transmission Control Protocol implementation for 64-bit UEFI Long Mode. The subsystem operates over IPv4, interfacing directly with the network device layer and providing reliable stream transport to user-space via the socket abstraction layer (`socket64.c`).

### 2. State Machine Robustness & Verification
1. **Three-Way Handshake (SYN -> SYN-ACK -> ACK)**:
   - Handshake initiation dynamically derives cryptographic ISN using SipHash-2-4 over the connection 4-tuple (`src_ip, src_port, dst_ip, dst_port`) combined with timer advance $M$.
   - TCB state transitions correctly from `CLOSED -> SYN_SENT -> ESTABLISHED` on active connect, and `LISTEN -> SYN_RECEIVED -> ESTABLISHED` on passive listener accept.
2. **Graceful Connection Termination (FIN Handshake)**:
   - Supports symmetric 4-way termination (`FIN -> ACK -> FIN -> ACK`) as well as simultaneous close.
   - Transitions correctly through `FIN_WAIT_1 -> FIN_WAIT_2 -> TIME_WAIT -> CLOSED`.
   - In TIME_WAIT, descriptors are marked for delayed reclamation to prevent stale segment collisions with successor connections.
3. **Reset Handling (RST)**:
   - In accordance with RFC 5961 / RFC 9293, incoming RST segments are strictly validated against the active receive window (`RCV.NXT <= SEG.SEQ < RCV.NXT + RCV.WND`).
   - Out-of-window RST segments are dropped without state corruption, mitigating blind reset attacks.
4. **Flow Control & Zero-Window Probing**:
   - Implements dynamic sliding window advertisement based on remaining socket receive buffer space.
   - When receive buffers fill, a zero-window ($0$) is advertised.
   - Senders enter persist timer mode, emitting periodic 1-byte window probes. Once user space drains the socket, an updated window update ACK is emitted immediately.
5. **Retransmission & MSS Enforcement**:
   - Computes segment lengths constrained by negotiated Maximum Segment Size (default $1460 \text{ bytes}$).
   - Employs exponential backoff retransmission timers initialized at 500 ms, backing off up to 8000 ms before aborting unacknowledged segments.

### 3. Verification & Test Evidence
- **Test ID**: `SEC-TCP-01`, `SEC-TCP-02`, `SEC-TCP-REL-01`
- **Serial Log Reference**:
  ```
  [TCP] Initialized TCP Protocol Engine (16 TCBs capacity)
  [TCP] Allocating TCB for local 10.0.2.15:49153 -> 10.0.2.2:8088
  [CRYPTO-PRNG] Generated RFC 6528 ISN: 0x8df3110b
  [TCP] State transition: CLOSED -> SYN_SENT (seq=0x8df3110b)
  [TCP] Received SYN-ACK from 10.0.2.2:8088 (seq=0x4a120001, ack=0x8df3110c)
  [TCP] State transition: SYN_SENT -> ESTABLISHED
  ```
- **Robustness Verdict**: **PASS**
