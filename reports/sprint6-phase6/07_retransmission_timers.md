# ELSEA OS – Sprint 6 Phase 6: Report 07
# Retransmission Timeout (RTO) & Timer Architecture

## 1. Reliability & Retransmission Overview

RFC 9293 §3.8 requires TCP to maintain a retransmission timer to recover lost segments without relying solely on duplicate ACKs. In ELSEA OS, reliability is driven by monotonic system ticks from the programmable timer / APIC timer.

```c
#define TCP_DEFAULT_RTO_MS     1000
#define TCP_MIN_RTO_MS         200
#define TCP_MAX_RTO_MS         60000
#define TCP_MAX_RETRIES        5
```

## 2. Timer Structure in TCB

```c
typedef struct {
    ...
    /* Retransmission Engine */
    uint32_t      rto_ms;          /* Current calculated RTO */
    uint64_t      timer_start;     /* System tick timestamp when segment sent */
    bool          timer_active;    /* True if retransmission timer is running */
    int           retries;         /* Current retransmission retry counter */
    ...
} tcp_conn_t;
```

## 3. Retransmission Engine Workflow

1. **Timer Activation**:
   - When a data segment or SYN is transmitted, `timer_start = scheduler64_get_ticks()` and `timer_active = true`.
2. **Acknowledgment Processing**:
   - When an ACK arrives advancing `snd_una`:
     - If all outstanding data is acknowledged (`conn->snd_una == conn->snd_nxt`), `timer_active = false` and `retries = 0`.
     - If partial data remains unacknowledged, `timer_start = scheduler64_get_ticks()` resets the timer.
3. **Timer Expiration & Exponential Backoff**:
   - On periodic polling or deferred work check:
     $$\text{elapsed\_ms} = (\text{current\_ticks} - \text{timer\_start}) \times 10$$
   - If $\text{elapsed\_ms} \ge \text{rto\_ms}$:
     - If `retries < TCP_MAX_RETRIES`:
       - Retransmit unacknowledged segment from `snd_una`.
       - Exponential backoff: $\text{rto\_ms} = \min(2 \times \text{rto\_ms}, \text{TCP\_MAX\_RTO\_MS})$.
       - Increment `s_tcp_stats.retransmissions` and `conn->retries`.
     - If `retries >= TCP_MAX_RETRIES`:
       - Connection considered dead. Send RST segment to remote host, transition state to `TCP_STATE_CLOSED`, increment `s_tcp_stats.timeouts`.
