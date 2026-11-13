# ELSEA OS – Sprint 7 Phase 1: Engineering Report 07
# Device Lifecycle State Machine Report

## 1. 9-State Lifecycle Model

Device nodes progress through nine formal lifecycle states defined in `src/arch/x86_64/devmgr/device64.h`:

```mermaid
stateDiagram-v2
    [*] --> DISCOVERED : Device Detected
    DISCOVERED --> IDENTIFIED : Hardware IDs read
    IDENTIFIED --> RESOURCES_ASSIGNED : MMIO/IRQ/BAR assigned
    RESOURCES_ASSIGNED --> DRIVER_MATCHED : Driver probe matches
    DRIVER_MATCHED --> INITIALIZING : Driver attach started
    INITIALIZING --> ACTIVE : Hardware operational
    INITIALIZING --> DEGRADED : Partial functionality
    ACTIVE --> DEGRADED : Health error
    ACTIVE --> STOPPED : Shutdown / Detach
    DEGRADED --> ACTIVE : Recovered
    DEGRADED --> FAILED : Unrecoverable
    INITIALIZING --> FAILED : Attach failed
    ACTIVE --> FAILED : Fault / Panic
    FAILED --> STOPPED : Forced cleanup
    FAILED --> INITIALIZING : Driver reload
    STOPPED --> INITIALIZING : Restart
```

| State | Numeric | Description |
| :--- | :--- | :--- |
| `DEV_STATE_DISCOVERED` | 1 | Physical or virtual hardware presence detected |
| `DEV_STATE_IDENTIFIED` | 2 | Bus location, vendor ID, device ID, class read |
| `DEV_STATE_RESOURCES_ASSIGNED` | 3 | Physical MMIO, IRQs, BARs, and DMA buffers tracked |
| `DEV_STATE_DRIVER_MATCHED` | 4 | Driver probe callback matched with highest score |
| `DEV_STATE_INITIALIZING` | 5 | Driver attach routine executing |
| `DEV_STATE_ACTIVE` | 6 | Fully initialized, operational, and serving requests |
| `DEV_STATE_DEGRADED` | 7 | Operational but experiencing non-fatal faults |
| `DEV_STATE_FAILED` | 8 | Hardware or driver error; halted operation |
| `DEV_STATE_STOPPED` | 9 | Cleanly suspended or detached |

## 2. Transition Rule Validation Engine

State transitions are mediated exclusively through `devmgr64_set_state(uint32_t device_id, dev_state_t new_state)`. The transition is validated against `devmgr64_is_valid_transition(from, to)`.

### 2.1 Enforced Invariants
- Direct leaps across uninitialized states (e.g. `DISCOVERED -> ACTIVE` or `ACTIVE -> DISCOVERED`) are rejected with `-EINVAL` (-22).
- Any operational device can transition to `DEV_STATE_FAILED` upon an unrecoverable hardware fault.
- Any operational device can transition to `DEV_STATE_STOPPED` during controlled system shutdown.
- Recovery from `FAILED` requires either `STOPPED` (cleanup) or `INITIALIZING` (retry).
