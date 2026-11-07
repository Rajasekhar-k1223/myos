# ELSEA OS Sprint 5 Phase 8: Storage Device Lifecycle Management

## 1. Explicit Device States
The storage manager defines six deterministic lifecycle states for all storage backends:

```
  [UNKNOWN]
      |
      v
[DISCOVERED]  --> Controller / Bus scanning locates hardware
      |
      v
[INITIALIZING]--> DMA allocation, queue pairs, HBA reset, IDENTIFY
      |
      v
   [READY]    --> Fully operational, verified read-only block access
      |
      +-----> [DEGRADED] (Transient I/O errors, recoverable retries)
      |           |
      v           v
   [FAILED] <-----+ (Repeated failures >= 5, controller unresponsive)
      |
      v
  [REMOVED]   --> Hot-unplug, port disconnect, or explicit unregistration
```

## 2. Failure Isolation
- **Controller Independence**: A failure or absence of an AHCI SATA controller does not degrade or disable an active NVMe controller, and vice versa.
- **Port Disconnection**: Unresponsive SATA ports or empty slots are marked inactive without halting controller initialization.
- **Bounded Polling**: All hardware command completions enforce bounded loops (50,000 to 100,000 iterations), preventing system deadlocks.
