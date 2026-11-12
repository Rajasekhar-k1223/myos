# ELSEA OS – Sprint 6 Phase 6: Report 03
# TCP State Machine & RFC 9293 Conformance

## 1. 11-State Connection State Machine

ELSEA OS implements the full set of 11 connection states defined in RFC 9293 §3.3.2:

```
                              +---------+
                              | CLOSED  |
                              +---------+
                             /           \
               passive open /             \ active open
               create TCB  /               \ create TCB, send SYN
                          v                 v
                  +------------+      +------------+
                  |   LISTEN   |      |  SYN_SENT  |
                  +------------+      +------------+
                        |                    |
            rcv SYN     |                    | rcv SYN+ACK
            send SYN+ACK|                    | send ACK
                        v                    v
                  +------------+      +------------+
                  |  SYN_RCVD  |      |ESTABLISHED |<---+
                  +------------+      +------------+    |
                        |                    |          |
            rcv ACK     |                    | rcv ACK  |
                        +------------------->+----------+
                                             |
                                  close /    | rcv FIN
                                 send FIN    | send ACK
                                             v
               +---------------+     +---------------+
               |  FIN_WAIT_1   |     |  CLOSE_WAIT   |
               +---------------+     +---------------+
               /               \             |
       rcv ACK/         rcv FIN \            | close /
      send nothing     send ACK  \           | send FIN
             v                     v         v
     +---------------+      +-------------+  +---------------+
     |  FIN_WAIT_2   |      |   CLOSING   |  |   LAST_ACK    |
     +---------------+      +-------------+  +---------------+
             |                     |                 |
      rcv FIN|              rcv ACK|          rcv ACK|
     send ACK|        delete TCB   |      delete TCB |
             v                     v                 v
     +---------------+      +-------------+  +---------------+
     |   TIME_WAIT   |----->|   CLOSED    |<-|    CLOSED     |
     +---------------+ 2MSL +-------------+  +---------------+
```

## 2. Supported State Transitions in `tcp64.c`

### Active Open Sequence
1. Application initiates connection via `tcp64_connect(remote_ip, remote_port, local_port)`.
2. TCB allocated, state set to `TCP_STATE_SYN_SENT`.
3. Outbound SYN sent with MSS option (`1460` bytes). `snd_nxt` set to `iss + 1`.
4. Inbound SYN+ACK received in `tcp64_receive()`:
   - Sets `irs = seq_num`, `rcv_nxt = seq_num + 1`, `snd_una = ack_num`, `snd_wnd = window_size`.
   - Sends ACK segment (`ack = rcv_nxt`, `seq = snd_nxt`).
   - Transitions to `TCP_STATE_ESTABLISHED`.

### Passive Open Sequence
1. Application starts listener via `tcp64_listen(port, backlog)`.
2. TCB marked `is_listener = true`, state set to `TCP_STATE_LISTEN`.
3. Inbound SYN arrives:
   - Server allocates a child TCB linked to remote 4-tuple.
   - Child state set to `TCP_STATE_SYN_RECEIVED`.
   - Transmits SYN+ACK (`seq = child->iss`, `ack = child->rcv_nxt`).
4. Inbound ACK arrives matching `ack_num == child->snd_nxt`:
   - Child transitions to `TCP_STATE_ESTABLISHED`.
   - Connection queued for application retrieval via `tcp64_accept()`.

### Connection Termination
1. **Active Close**:
   - `tcp64_close()` transmits FIN (`seq = snd_nxt`), transitions to `TCP_STATE_FIN_WAIT_1`.
   - Receiving ACK transitions to `TCP_STATE_FIN_WAIT_2`.
   - Receiving peer's FIN sends final ACK, transitions to `TCP_STATE_TIME_WAIT`.
2. **Passive Close**:
   - Inbound FIN in `TCP_STATE_ESTABLISHED` sends ACK, transitions to `TCP_STATE_CLOSE_WAIT`.
   - Application calls `tcp64_close()`, sending FIN, transitions to `TCP_STATE_LAST_ACK`.
   - Receiving peer's ACK transitions to `TCP_STATE_CLOSED`.
3. **Simultaneous Close**:
   - In `FIN_WAIT_1`, arrival of peer FIN (without ACK) sends ACK, transitions to `TCP_STATE_CLOSING`.
   - Subsequent ACK transitions directly to `TCP_STATE_TIME_WAIT`.
4. **Abort**:
   - Valid incoming RST or explicit call to `tcp64_abort()` immediately resets TCB to `TCP_STATE_CLOSED` and marks slot free.
