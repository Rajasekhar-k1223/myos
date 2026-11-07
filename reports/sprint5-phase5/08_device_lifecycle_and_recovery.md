# ELSEA OS Sprint 5 Phase 5: Device Lifecycle and Resilience

## 1. Lifecycle States

Every USB HID device attached to ELSEA OS transitions through a defined state lifecycle:

```
[ Physical Attachment / Port Reset ]
                 │
                 ▼
          1. UNATTACHED
                 │
                 ▼ (Enable Slot + Address Device)
           2. ADDRESSED
                 │
                 ▼ (Config & Endpoint Setup)
          3. CONFIGURED
                 │
                 ▼ (Initial Transfer Submitted)
            4. STREAMING
                 │
                 ├─► Transfer Event (Success/Short) ──► Re-arm & Return to STREAMING
                 │
                 ├─► Endpoint Error / Stall ──────────► Reset Transfer & Re-arm
                 │
                 ▼ (Port Disconnect / Detach)
          5. DETACHED ──► Deallocate DMA Buffers & Return to Pool
```

---

## 2. Failure Modes and Fault Isolation

The HID subsystem enforces rigorous fault tolerance policies:

1. **Endpoint Stall Recovery**:
   If a transfer event returns an error completion code (e.g. `TRB_COMP_STALL_ERR`), `hid64_poll()` increments `transfer_errors` and re-submits a clean Normal TRB to clear the transaction state without kernel crash.
2. **Device Disconnection Resiliency**:
   When a device is detached (`hid64_detach_device()`):
   - Active DMA buffers (`ep_ring_buf` and `report_buf`) are zeroed and released back to `dma64`.
   - The device entry is removed from the `input64` device registry.
   - Any currently pressed keys from that keyboard are safely synthesized as released to prevent stuck keys.
   - Other connected devices (such as an attached mouse) continue functioning without interruption.
3. **Queue Overflow Protection**:
   If userspace stalls and the 256-entry input queue fills completely, new events increment `s_stats.queue_overflows` and `s_stats.dropped_events` rather than overwriting unread events or corrupting memory.
