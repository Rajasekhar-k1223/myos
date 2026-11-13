# ELSEA OS – Sprint 7 Phase 2 Engineering Report 07
# Graceful Quiesce Sequence & Process/Driver Shutdown Pipeline

## 1. Objective
A hard power cutoff or instant reset risks dirty filesystem states, lost database transactions, dangling socket connections, and hardware controller lockups. ELSEA OS implements a deterministic 4-stage graceful quiesce pipeline prior to triggering power transitions.

## 2. Four-Stage Quiesce Pipeline
The pipeline is executed inside `power64_graceful_quiesce()` before disabling interrupts:

```
[User / Syscall Request]
          │
          ▼
┌────────────────────────────────────────────────────────┐
│ Stage 1: Filesystem & Storage Quiesce                  │
│ • Flush dirty buffers via storage_flush()              │
│ • Flush all registered block devices (dev->ops->flush) │
│ • Commit metadata to disk                              │
└────────────────────────────────────────────────────────┘
          │
          ▼
┌────────────────────────────────────────────────────────┐
│ Stage 2: Network Stack Quiesce                         │
│ • Close all active TCP/UDP sockets (socket64_close)    │
│ • Transmit FIN/RST control frames                      │
│ • Disable NIC DMA RX/TX engines                        │
└────────────────────────────────────────────────────────┘
          │
          ▼
┌────────────────────────────────────────────────────────┐
│ Stage 3: Unified Device Manager Driver Detach          │
│ • Iterate device tree in devmgr64                      │
│ • Call detach() on attached device drivers             │
│ • Transition nodes to DEV_STATE_STOPPED                │
└────────────────────────────────────────────────────────┘
          │
          ▼
┌────────────────────────────────────────────────────────┐
│ Stage 4: Processor Cache Writeback & Memory Barrier    │
│ • Execute wbinvd (Write Back and Invalidate Cache)     │
│ • Ensure all CPU caches are flushed to main RAM        │
│ • Disable hardware interrupts (cli)                    │
└────────────────────────────────────────────────────────┘
          │
          ▼
[Execute ACPI S5 Write / Hardware Reset]
```

## 3. Subsystem Handlers
1. **Storage Sync**:
   Iterates through registered storage devices in `devmgr64` matching `DEV_CLASS_STORAGE` or invoking `storage_flush()`. Each driver executes its writeback barrier.
2. **Network Quiesce**:
   Iterates active socket table entries in `socket64`, sending clean disconnects and quiescing the e1000 controller.
3. **Driver Detach**:
   Iterates devices registered in `devmgr64`. Invokes driver detachment handlers, transitioning devices from `DEV_STATE_ATTACHED` to `DEV_STATE_STOPPED`.
4. **Cache Flushing**:
   Issues the x86-64 `wbinvd` privileged instruction to write back all dirty L1, L2, and L3 caches to RAM and external storage controllers.

## 4. Empirical Validation
Live telemetry captured in `serial_shutdown.log` and `serial_reboot.log`:
- `[PASS] PWR-QUIESCE-FS-01`: Storage buffers flushed.
- `[PASS] PWR-QUIESCE-NET-01`: Network stack quiesced.
- `[PASS] PWR-QUIESCE-DEV-01`: 10 hardware nodes transitioned to `DEV_STATE_STOPPED`.
- `[PASS] PWR-QUIESCE-CPU-01`: Cache writeback executed.
Zero disk corruption observed across 5 consecutive reboot/poweroff cycles.
