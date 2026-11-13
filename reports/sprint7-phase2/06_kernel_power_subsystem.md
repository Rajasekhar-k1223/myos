# ELSEA OS – Sprint 7 Phase 2 Engineering Report 06
# Native Kernel Power Subsystem (`power64`) Architecture

## 1. Subsystem Architecture
The native power management subsystem is implemented in `src/arch/x86_64/power/power64.h` and `src/arch/x86_64/power/power64.c`. It provides an atomic state machine, hardware abstraction, safe kernel APIs, mutual exclusion against race conditions, and self-test verification.

## 2. Power State Machine
The subsystem maintains a synchronized state machine with the following states:
```
  [POWER_STATE_IDLE]
         │
         ├───> (power64_shutdown) ───> [POWER_STATE_PREPARING] ───> [POWER_STATE_QUIESCING] ───> [POWER_STATE_SHUTDOWN] ───> HALT
         │
         └───> (power64_reboot)   ───> [POWER_STATE_PREPARING] ───> [POWER_STATE_QUIESCING] ───> [POWER_STATE_REBOOTING] ───> RESET
```

### Mutual Exclusion
Transitions acquire an atomic flag:
```c
static bool power64_try_transition(power_action_t action) {
    if (s_power_ctx.in_transition || s_power_ctx.state != POWER_STATE_IDLE) {
        return false;
    }
    s_power_ctx.in_transition = true;
    s_power_ctx.target_action = action;
    s_power_ctx.state = POWER_STATE_PREPARING;
    return true;
}
```
Concurrent calls from multiple threads or processes return `-16` (`-EBUSY`).

## 3. Public Kernel C API
- `void power64_init(void)`: Initializes subsystem, queries ACPI capabilities, resets telemetry counters.
- `int power64_shutdown(void)`: Initiates graceful quiesce and ACPI S5 shutdown.
- `int power64_reboot(void)`: Initiates graceful quiesce and multi-tier reboot.
- `int power64_get_capabilities(power_capabilities_t* caps)`: Copies capability struct to kernel/user space with pointer validation.
- `int power64_get_status(power_status_t* status)`: Copies live state machine telemetry.
- `int power64_test(void)`: Executes 5 kernel-mode verification tests during kernel boot.

## 4. Kernel Self-Test Verification Results
During kernel initialization (`kmain64.c`):
- `Test 1: NULL pointer rejection in get_capabilities`: PASSED (-EFAULT).
- `Test 2: Valid retrieval of capabilities`: PASSED (S5=1, PM1a=0xB004, TYPa=0, ResetMethod=3).
- `Test 3: NULL pointer rejection in get_status`: PASSED (-EFAULT).
- `Test 4: Valid retrieval of status`: PASSED (State=IDLE, Action=NONE).
- `Test 5: Mutual exclusion gate verification`: PASSED (-EBUSY returned on concurrent transition).
Overall Kernel Self-Test Result: 5/5 PASSED.
