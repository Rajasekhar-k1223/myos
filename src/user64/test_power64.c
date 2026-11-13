#include "libelsea64.h"

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    println("=======================================================");
    println("  ELSEA OS Sprint 7 Phase 2: Ring 3 Power Subsystem Test");
    println("=======================================================");

    int pass_count = 0;
    int total_tests = 6;

    /* ─── Test 1: Reject NULL Pointer for Capabilities (-EFAULT) ─────── */
    int r1 = sys_power_get_caps(NULL);
    if (r1 == -14) {
        println("[TEST-POWER 1] PASS: sys_power_get_caps(NULL) returned -EFAULT (-14)");
        pass_count++;
    } else {
        printf("[TEST-POWER 1] FAIL: Expected -14, got %d\n", r1);
    }

    /* ─── Test 2: Retrieve Capabilities Successfully ──────────────────── */
    power_caps_user_t caps;
    memset(&caps, 0, sizeof(caps));
    int r2 = sys_power_get_caps(&caps);
    if (r2 == 0 && caps.s5_supported == 1 && caps.pm1a_port != 0 && caps.aml_s5_verified == 1) {
        printf("[TEST-POWER 2] PASS: Valid capabilities: S5=%d, PM1a=0x%04x, TYPa=%d, ResetMethod=%d\n",
               caps.s5_supported, caps.pm1a_port, caps.slp_typ_a, caps.reset_method);
        pass_count++;
    } else {
        printf("[TEST-POWER 2] FAIL: Capabilities retrieval failed: r=%d, S5=%d, PM1a=0x%x\n",
               r2, caps.s5_supported, caps.pm1a_port);
    }

    /* ─── Test 3: Reject NULL Pointer for Status (-EFAULT) ───────────── */
    int r3 = sys_power_status(NULL);
    if (r3 == -14) {
        println("[TEST-POWER 3] PASS: sys_power_status(NULL) returned -EFAULT (-14)");
        pass_count++;
    } else {
        printf("[TEST-POWER 3] FAIL: Expected -14, got %d\n", r3);
    }

    /* ─── Test 4: Retrieve Power Status Successfully ──────────────────── */
    power_status_user_t status;
    memset(&status, 0, sizeof(status));
    int r4 = sys_power_status(&status);
    if (r4 == 0 && status.current_state == POWER_STATE_IDLE && status.last_action == POWER_ACTION_NONE) {
        printf("[TEST-POWER 4] PASS: Power Status verified: State=IDLE, Action=NONE, Uptime=%lus\n",
               status.uptime_seconds);
        pass_count++;
    } else {
        printf("[TEST-POWER 4] FAIL: Status retrieval failed: r=%d, State=%d\n",
               r4, status.current_state);
    }

    /* ─── Test 5: Verify Non-Root Privilege Enforcement for Shutdown ──── */
    /* Drop privilege to non-root UID 1000 */
    sys_setuid(1000);
    uint32_t uid = sys_getuid();
    if (uid == 1000) {
        int r_sd = sys_power_shutdown();
        if (r_sd == -1) {
            println("[TEST-POWER 5] PASS: Non-root shutdown rejected with -EPERM (-1)");
            pass_count++;
        } else {
            printf("[TEST-POWER 5] FAIL: Expected -1 for non-root shutdown, got %d\n", r_sd);
        }
    } else {
        println("[TEST-POWER 5] FAIL: Failed to switch to UID 1000");
    }

    /* ─── Test 6: Verify Non-Root Privilege Enforcement for Reboot ────── */
    int r_rb = sys_power_reboot();
    if (r_rb == -1) {
        println("[TEST-POWER 6] PASS: Non-root reboot rejected with -EPERM (-1)");
        pass_count++;
    } else {
        printf("[TEST-POWER 6] FAIL: Expected -1 for non-root reboot, got %d\n", r_rb);
    }

    println("-------------------------------------------------------");
    if (pass_count == total_tests) {
        printf("[TEST-POWER64] ALL TESTS PASSED (%d/%d)\n", pass_count, total_tests);
    } else {
        printf("[TEST-POWER64] TEST SUITE FAILED (%d/%d passed)\n", pass_count, total_tests);
    }
    println("=======================================================");

    return (pass_count == total_tests) ? 0 : 1;
}
