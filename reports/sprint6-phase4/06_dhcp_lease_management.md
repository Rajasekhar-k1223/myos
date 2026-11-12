# Sprint 6 Phase 4: DHCP Lease Management & Renewal Architecture

## 1. RFC 2131 Lease Timers

Per RFC 2131 Section 4.4.5, lease acquisition establishes three deterministic timestamps:

1. **Lease Duration ($T_{lease}$)**: The total lease grant period (Option 51, e.g. 86400 seconds / 24 hours).
2. **Renewal Timer ($T_1$)**: Computed as $50\%$ of $T_{lease}$ ($T_1 = 0.50 \times T_{lease}$). When $T_1$ expires, the client transitions to `DHCP_STATE_RENEWING` and begins transmitting unicast `DHCPREQUEST` packets directly to the leasing server.
3. **Rebind Timer ($T_2$)**: Computed as $87.5\%$ ($7/8$) of $T_{lease}$ ($T_2 = 0.875 \times T_{lease}$). If the leasing server fails to respond to renewal requests and $T_2$ expires, the client transitions to `DHCP_STATE_REBINDING` and broadcasts `DHCPREQUEST` packets to any available DHCP server.
4. **Lease Expiration**: If neither renewal nor rebinding succeeds before the total lease duration expires, the client releases the lease, reverts to `DHCP_STATE_INIT`, and restores static network configuration.

## 2. Timer Calculation & Tick Representation

In ELSEA OS, system time is tracked via `scheduler64_get_ticks()` operating at 100 Hz (10 ms per tick). Timers are scaled accordingly:

```c
uint64_t lease_ticks = (uint64_t)lease_sec * 100;
nif->lease_duration_sec = lease_sec;
nif->lease_acquired_tick = scheduler64_get_ticks();
nif->lease_t1_tick = nif->lease_acquired_tick + (lease_ticks / 2);
nif->lease_t2_tick = nif->lease_acquired_tick + ((lease_ticks * 7) / 8);
nif->lease_expires_tick = nif->lease_acquired_tick + lease_ticks;
```

## 3. In-Kernel Periodic Lease Monitor

The function `dhcp64_periodic(net_device_t* dev)` is called periodically from kernel housekeeping or deferred work queues:
- Inspects the active interface's current tick against $T_1$, $T_2$, and expiration timestamps.
- Drives automatic transitions to `DHCP_STATE_RENEWING` and `DHCP_STATE_REBINDING`.
- On expiration, invokes `netif_apply_static_fallback()` to guarantee uninterrupted network accessibility.
