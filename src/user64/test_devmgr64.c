#include "libelsea64.h"

#define TEST_PASS(desc) printf("[PASS] %s\n", desc)
#define TEST_FAIL(desc) do { printf("[FAIL] %s\n", desc); failures++; } while(0)

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    int failures = 0;

    println("================================================================================");
    println("          ELSEA OS Sprint 7 Phase 1 Device Manager Ring 3 Test Suite            ");
    println("================================================================================");

    /* Test 1: Device Count Query */
    int count = sys_dev_get_count();
    if (count > 0 && count <= 128) {
        printf("[TEST-1] PASS: sys_dev_get_count() returned %d active devices\n", count);
    } else {
        TEST_FAIL("sys_dev_get_count() returned invalid count");
    }

    /* Test 2: Valid Device Info Query */
    dev_info_user_t info1;
    int r1 = sys_dev_get_info(1, &info1);
    if (r1 == 0 && info1.device_id == 1 && info1.name[0] != '\0') {
        printf("[TEST-2] PASS: Root device #1 retrieved successfully ('%s', %s)\n",
               info1.name, dev_class_name(info1.device_class));
    } else {
        TEST_FAIL("Failed to retrieve device #1 info");
    }

    /* Test 3: Invalid Device ID Rejection (-ENODEV) */
    dev_info_user_t dummy;
    int r_bad_id = sys_dev_get_info(999, &dummy);
    int r_zero_id = sys_dev_get_info(0, &dummy);
    if (r_bad_id == -19 && r_zero_id == -19) {
        TEST_PASS("sys_dev_get_info() with out-of-bounds / zero ID correctly rejected with -ENODEV");
    } else {
        TEST_FAIL("sys_dev_get_info() with invalid ID did not return -ENODEV");
    }

    /* Test 4: Memory Safety & Pointer Validation (-EFAULT) */
    int r_null = sys_dev_get_info(1, NULL);
    int r_kern = sys_dev_get_info(1, (dev_info_user_t*)0xFFFF800000000000ULL);
    if (r_null == -14 && r_kern == -14) {
        TEST_PASS("sys_dev_get_info() with NULL or kernel-space pointer rejected with -EFAULT");
    } else {
        TEST_FAIL("sys_dev_get_info() failed to reject invalid pointers with -EFAULT");
    }

    /* Test 5: Resource Enumeration & Query */
    bool found_resource = false;
    for (int i = 1; i <= count; i++) {
        dev_info_user_t d;
        if (sys_dev_get_info((uint32_t)i, &d) == 0 && d.resource_count > 0) {
            dev_res_user_t res;
            int r_res = sys_dev_get_resrc(d.device_id, 0, &res);
            if (r_res == 0 && res.resource_id > 0) {
                found_resource = true;
                printf("[TEST-5] PASS: Device #%d ('%s') resource #0 retrieved (Res ID #%d, Base 0x%x)\n",
                       d.device_id, d.name, res.resource_id, (uint32_t)res.base);
                break;
            }
        }
    }
    if (found_resource) {
        TEST_PASS("Device resource lookup verified across populated devices");
    } else {
        TEST_FAIL("No resources could be queried from devices");
    }

    /* Test 6: Invalid Resource Index Rejection (-EINVAL) */
    dev_res_user_t r_dummy;
    int r_bad_res = sys_dev_get_resrc(1, 99, &r_dummy);
    if (r_bad_res == -22) {
        TEST_PASS("sys_dev_get_resrc() with out-of-bounds index rejected with -EINVAL");
    } else {
        TEST_FAIL("sys_dev_get_resrc() did not return -EINVAL for out-of-bounds index");
    }

    /* Test 7: Privilege Separation & Unauthorized Configuration Rejection (-EPERM) */
    /* Switch to non-root UID 1001 */
    sys_setuid(1001);
    uint32_t current_uid = sys_getuid();
    if (current_uid == 1001) {
        int r_ctrl = sys_dev_control(1, 0x1234);
        if (r_ctrl == -1) { /* -EPERM */
            TEST_PASS("Non-root UID 1001 rejected with -EPERM on sys_dev_control()");
        } else {
            TEST_FAIL("Non-root UID 1001 was not rejected with -EPERM");
        }
    } else {
        TEST_FAIL("Failed to set UID to 1001");
    }
    /* Restore UID 0 */
    sys_setuid(0);

    /* Test 8: Subsystem Coverage Check */
    bool has_cpu = false, has_pci = false, has_net = false, has_storage = false, has_disp = false;
    for (int i = 1; i <= count; i++) {
        dev_info_user_t d;
        if (sys_dev_get_info((uint32_t)i, &d) == 0) {
            if (d.device_class == 2) has_cpu = true;      /* PROCESSOR */
            if (d.has_pci) has_pci = true;
            if (d.device_class == 5) has_net = true;      /* NETWORK */
            if (d.device_class == 4) has_storage = true;  /* STORAGE */
            if (d.device_class == 6) has_disp = true;     /* DISPLAY */
        }
    }

    if (has_cpu && has_pci && has_net && has_storage && has_disp) {
        TEST_PASS("Comprehensive platform device classes present (CPU, PCI, Network, Storage, Display)");
    } else {
        TEST_FAIL("Missing required hardware classes in device registry");
    }

    println("================================================================================");
    if (failures == 0) {
        println("ALL RING 3 DEVICE MANAGER TESTS PASSED! (0 failures)");
        return 0;
    } else {
        printf("DEVICE MANAGER TESTS COMPLETED WITH %d FAILURES!\n", failures);
        return 1;
    }
}
