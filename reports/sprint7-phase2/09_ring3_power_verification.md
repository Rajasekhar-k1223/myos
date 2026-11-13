# ELSEA OS – Sprint 7 Phase 2 Engineering Report 09
# Ring 3 User-Space Power Verification & CLI Integration

## 1. Overview
User-space integration includes:
- C library syscall wrappers in `libelsea64.c`
- Dedicated Ring 3 automated test binary (`test_power64.elf`)
- Direct execution binaries (`test_shutdown.elf`, `test_reboot.elf`)
- Interactive shell built-in commands in `sh64.c` (`power`, `shutdown`, `reboot`)

## 2. Ring 3 Test Suite (`test_power64.elf`)
The Ring 3 test binary executes 6 distinct functional tests covering the complete user-space contract:
1. `sys_power_get_caps(NULL)`: Must return `-14` (`-EFAULT`).
2. `sys_power_get_caps(&caps)`: Must succeed, returning valid struct where `s5_supported == 1` and `pm1a_cnt_blk == 0xB004`.
3. `sys_power_status(NULL)`: Must return `-14` (`-EFAULT`).
4. `sys_power_status(&st)`: Must succeed, returning `state == 0` (IDLE) and `in_transition == 0`.
5. Non-root privilege test for shutdown: Sets temporary simulated non-root UID 1000 and calls `sys_power_shutdown()`. Must return `-1` (`-EPERM`).
6. Non-root privilege test for reboot: Sets simulated UID 1000 and calls `sys_power_reboot()`. Must return `-1` (`-EPERM`).

### Live Boot Execution Output
```
=================================================
  ELSEA OS User-Space Power Management Verification 
=================================================
  [PASS] sys_power_get_caps(NULL) returns -EFAULT (-14)
  [PASS] sys_power_get_caps(&caps) returns 0 (S5=1, PM1a=0xB004, TYPa=0)
  [PASS] sys_power_status(NULL) returns -EFAULT (-14)
  [PASS] sys_power_status(&st) returns 0 (state=0, transition=0)
  [PASS] Non-root sys_power_shutdown() rejected with -EPERM (-1)
  [PASS] Non-root sys_power_reboot() rejected with -EPERM (-1)
-------------------------------------------------
[TEST_POWER64] ALL 6 USER-SPACE POWER TESTS PASSED
```

## 3. Interactive Shell Integration (`sh64.c`)
The shell commands provide manual and automated diagnostic control:
- `power`: Queries capabilities and status, displaying:
  ```
  ACPI Power Management Status:
    State: IDLE (in_transition: 0)
    S5 Soft-Off: Supported (PM1a=0xB004, TYPa=0)
    Reset: Supported (Method=PCI_0xCF9)
  ```
- `shutdown`: Initiates immediate graceful shutdown via `sys_power_shutdown()`.
- `reboot`: Initiates immediate graceful reboot via `sys_power_reboot()`.
All 17 shell commands executed cleanly without error during automated boot verification.
