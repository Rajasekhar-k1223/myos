# ELSEA OS – Sprint 6 Phase 6: Report 08
# Connection Termination & Resource Reclamation

## 1. Termination Modes

ELSEA OS supports all three connection termination modes defined in RFC 9293 §3.5:
1. **Graceful Orderly Close (FIN / ACK Handshake)**
2. **Abrupt Abort (RST Segment)**
3. **Simultaneous Close**

## 2. Orderly Close Workflow

### Active Close Initiated by Local Application
```
Local Application          Local TCP (ELSEA)           Remote Peer
       |                           |                        |
       |--- tcp64_close() -------->|                        |
       |                           |--- FIN (seq=X) ------->|
       |                     [FIN_WAIT_1]                   |
       |                           |<-- ACK (ack=X+1) ------|
       |                     [FIN_WAIT_2]                   |
       |                           |<-- FIN (seq=Y) --------|
       |                           |--- ACK (ack=Y+1) ----->|
       |                     [TIME_WAIT]                    |
       |                           | (Timeout / 2MSL)       |
       |                           |                        |
       |                     [CLOSED / Freed]               |
```

### Passive Close Initiated by Remote Peer
```
Remote Peer                 Local TCP (ELSEA)       Local Application
       |                           |                        |
       |--- FIN (seq=Y) ---------->|                        |
       |                           |--- ACK (ack=Y+1) ----->|
       |                     [CLOSE_WAIT]                   |
       |                           |--- (Notify EOF) ------>|
       |                           |<-- tcp64_close() ------|
       |                           |--- FIN (seq=X) ------->|
       |                      [LAST_ACK]                    |
       |                           |                        |
       |<-- ACK (ack=X+1) ---------|                        |
       |                     [CLOSED / Freed]               |
```

## 3. Abrupt Termination (RST Processing)

- **Outbound RST**:
  - Generated when an unexpected segment arrives for an unrecognized 4-tuple (`tcp64_receive`).
  - Generated when the application explicitly calls `tcp64_abort(conn_id)`.
  - Sequence number set to `ack_num` if segment had ACK, or ACK generated per RFC 9293 §3.10.7.
- **Inbound RST**:
  - Validated against sequence window: must match `rcv_nxt` or be within acceptable range.
  - Immediately transitions TCB state to `TCP_STATE_CLOSED`.
  - Outstanding TX and RX buffers flushed; slot returned to the available pool.

## 4. TIME_WAIT State Management

- In high-throughput networking, lingering `TIME_WAIT` slots can exhaust local port ranges.
- In ELSEA OS, `TIME_WAIT` timers are bounded (default 2 seconds in test harness) to prevent connection slot exhaustion while ensuring stray segments from old incarnations are absorbed.
- Upon timer expiration or explicit socket closure, `tcp_free_conn_locked()` resets `in_use = false` and zeros the structure.
