# ELSEA OS – Sprint 7 Phase 2 Engineering Report 08
# Native Power Management System Call ABI & Security Enforcement

## 1. System Call Allocation
Sprint 7 Phase 2 introduces four native system calls in `src/arch/x86_64/kernel/syscall64.h` and `syscall64.c`. Existing system call numbers (1–50) remain strictly untouched.

| Syscall Number | Constant Name | Signature | Access Level | Description |
|---|---|---|---|---|
| 51 | `SYS_POWER_SHUTDOWN` | `int sys_power_shutdown(void)` | Root (UID 0) | Gracefully shuts down system via ACPI S5 |
| 52 | `SYS_POWER_REBOOT` | `int sys_power_reboot(void)` | Root (UID 0) | Gracefully reboots system via hardware reset |
| 53 | `SYS_POWER_GET_CAPS` | `int sys_power_get_caps(power_capabilities_t* caps)` | Any User | Queries ACPI power capabilities |
| 54 | `SYS_POWER_STATUS` | `int sys_power_status(power_status_t* st)` | Any User | Queries live power state telemetry |

## 2. Security & Privilege Validation
Power operations are security-critical: unauthorized unprivileged execution could lead to denial of service.

### Privilege Check (UID 0 Enforcement)
For `SYS_POWER_SHUTDOWN` and `SYS_POWER_REBOOT`:
```c
if (cur && cur->uid != 0) {
    regs->rax = (uint64_t)-1; // -EPERM
    break;
}
```
Non-root processes (e.g. UID 1000) are rejected with `-EPERM` (`-1`).

### Pointer Validation (`copy_to_user64`)
For `SYS_POWER_GET_CAPS` and `SYS_POWER_STATUS`:
User pointers are validated using `check_user_ptr64()` and `copy_to_user64()`.
- If pointer is NULL: returns `-14` (`-EFAULT`).
- If pointer is in kernel space (`>= 0xFFFF800000000000`): returns `-14` (`-EFAULT`).
- If pointer wraps or crosses page boundary improperly: returns `-14` (`-EFAULT`).

## 3. Data Structures
```c
typedef struct {
    uint8_t  s5_supported;
    uint8_t  s5_slp_typa;
    uint8_t  s5_slp_typb;
    uint8_t  reset_supported;
    uint8_t  reset_method;
    uint16_t pm1a_cnt_blk;
    uint16_t pm1b_cnt_blk;
    uint16_t reset_reg_addr;
} power_capabilities_t;

typedef struct {
    uint8_t  state;
    uint8_t  target_action;
    uint8_t  in_transition;
    uint8_t  reserved;
    uint32_t transition_start_ms;
} power_status_t;
```

## 4. Test Verification
Verified by Ring 3 test suite `test_power64.elf`:
- Root privilege test: UID 0 allowed.
- Non-root test: UID 1000 rejected with `-EPERM` (Tests `PWR-PRIV-SD-01` and `PWR-PRIV-RB-01`).
- NULL pointer test: Rejected with `-EFAULT` (Tests `PWR-RING3-T1-01` and `PWR-RING3-T3-01`).
