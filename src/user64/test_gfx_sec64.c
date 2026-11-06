#include "libelsea64.h"

static int g_tests_passed = 0;
static int g_tests_total = 0;

static void report_test(const char* id, const char* desc, bool pass, int code) {
    g_tests_total++;
    if (pass) {
        g_tests_passed++;
        printf("  [PASS] %s: %s (code %d)\n", id, desc, code);
    } else {
        printf("  [FAIL] %s: %s (code %d)\n", id, desc, code);
    }
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    println("\n=======================================================");
    println("  ELSEA OS x86-64 Graphics Service Security Test Suite");
    println("=======================================================");

    /* Valid static draw buffer in userspace BSS */
    static uint32_t s_test_surface[100 * 100];
    for (int i = 0; i < 100 * 100; i++) {
        s_test_surface[i] = 0x0038BDF8; /* Cyan */
    }

    /* 1. Valid GFX_INFO request */
    gfx_info_t valid_info;
    int rc1 = sys_gfx_info(&valid_info);
    bool p1 = (rc1 == 0 && valid_info.width == 1280 && valid_info.height == 800 && valid_info.bpp == 32);
    report_test("GFX-01", "Valid display information request", p1, rc1);

    /* 2. Invalid GFX_INFO: NULL pointer */
    int rc2 = sys_gfx_info(NULL);
    report_test("GFX-02", "GFX_INFO rejection of NULL buffer pointer", rc2 == -14, rc2);

    /* 3. Invalid GFX_INFO: Kernel-space pointer (0xFFFF800000000000) */
    int rc3 = sys_gfx_info((gfx_info_t*)0xFFFF800000000000ULL);
    report_test("GFX-03", "GFX_INFO rejection of kernel-space pointer", rc3 == -14, rc3);

    /* 4. Invalid GFX_INFO: Low memory pointer (< 2MB) */
    int rc4 = sys_gfx_info((gfx_info_t*)0x1000ULL);
    report_test("GFX-04", "GFX_INFO rejection of low memory / null page pointer", rc4 == -14, rc4);

    /* 5. Invalid GFX_INFO: Read-only user code address */
    int rc5 = sys_gfx_info((gfx_info_t*)&main);
    report_test("GFX-05", "GFX_INFO rejection of read-only code section target", rc5 == -14, rc5);

    /* 6. Valid GFX_PRESENT surface blit */
    gfx_present_t valid_req;
    valid_req.x = 10;
    valid_req.y = 10;
    valid_req.width = 100;
    valid_req.height = 100;
    valid_req.pitch = 400;
    valid_req.buffer = s_test_surface;
    int rc6 = sys_gfx_present(&valid_req);
    report_test("GFX-06", "Valid surface presentation to hardware framebuffer", rc6 == 0, rc6);

    /* 7. Invalid GFX_PRESENT: NULL request pointer */
    int rc7 = sys_gfx_present(NULL);
    report_test("GFX-07", "GFX_PRESENT rejection of NULL request pointer", rc7 == -14, rc7);

    /* 8. Invalid GFX_PRESENT: NULL buffer pointer */
    gfx_present_t req_null_buf = valid_req;
    req_null_buf.buffer = NULL;
    int rc8 = sys_gfx_present(&req_null_buf);
    report_test("GFX-08", "GFX_PRESENT rejection of NULL surface buffer", rc8 == -14, rc8);

    /* 9. Invalid GFX_PRESENT: Kernel-space surface buffer */
    gfx_present_t req_kbuf = valid_req;
    req_kbuf.buffer = (const void*)0xFFFF800000000000ULL;
    int rc9 = sys_gfx_present(&req_kbuf);
    report_test("GFX-09", "GFX_PRESENT rejection of kernel-space buffer address", rc9 == -14, rc9);

    /* 10. GFX_PRESENT: Zero-sized surface (width = 0 or height = 0) -> safe no-op */
    gfx_present_t req_zero = valid_req;
    req_zero.width = 0;
    int rc10a = sys_gfx_present(&req_zero);
    req_zero.width = 100;
    req_zero.height = 0;
    int rc10b = sys_gfx_present(&req_zero);
    report_test("GFX-10", "Zero-sized surface safe no-op handling", rc10a == 0 && rc10b == 0, rc10a);

    /* 11. GFX_PRESENT: Out-of-bounds coordinates (x >= 1280 or y >= 800) */
    gfx_present_t req_oob_coord = valid_req;
    req_oob_coord.x = 1280;
    int rc11 = sys_gfx_present(&req_oob_coord);
    report_test("GFX-11", "GFX_PRESENT rejection of out-of-bounds start coordinates", rc11 == -22, rc11);

    /* 12. GFX_PRESENT: Excessively large dimensions (width > 1280) */
    gfx_present_t req_large_dim = valid_req;
    req_large_dim.width = 5000;
    int rc12 = sys_gfx_present(&req_large_dim);
    report_test("GFX-12", "GFX_PRESENT rejection of surface dimensions exceeding screen", rc12 == -22, rc12);

    /* 13. GFX_PRESENT: Coordinate + dimension integer overflow */
    gfx_present_t req_overflow = valid_req;
    req_overflow.x = 100;
    req_overflow.width = 0xFFFFFFFF;
    int rc13 = sys_gfx_present(&req_overflow);
    report_test("GFX-13", "GFX_PRESENT rejection of coordinate addition integer overflow", rc13 == -22, rc13);

    /* 14. GFX_PRESENT: Pitch smaller than row bytes */
    gfx_present_t req_bad_pitch = valid_req;
    req_bad_pitch.width = 100; /* row bytes = 400 */
    req_bad_pitch.pitch = 50;  /* pitch < 400 */
    int rc14 = sys_gfx_present(&req_bad_pitch);
    report_test("GFX-14", "GFX_PRESENT rejection of stride pitch underflow", rc14 == -22, rc14);

    /* 15. GFX_PRESENT: Unmapped user memory buffer */
    gfx_present_t req_unmapped = valid_req;
    req_unmapped.buffer = (const void*)0x0000100000000000ULL;
    int rc15 = sys_gfx_present(&req_unmapped);
    report_test("GFX-15", "GFX_PRESENT rejection of unmapped userspace buffer address", rc15 == -14, rc15);

    /* 16. GFX_PRESENT: Rapid repeated rendering calls (Stress test 100 cycles) */
    int stress_ok = 1;
    for (int i = 0; i < 100; i++) {
        valid_req.x = (i * 5) % 1100;
        valid_req.y = (i * 3) % 650;
        if (sys_gfx_present(&valid_req) != 0) {
            stress_ok = 0;
            break;
        }
    }
    report_test("GFX-16", "Rapid repeated surface presentation stress (100 cycles)", stress_ok == 1, stress_ok ? 0 : -1);

    /* 17. SYS_GET_EVENT: Valid event query */
    input_event_t ev;
    int rc17 = sys_get_event(&ev);
    bool p17 = (rc17 == 0 || rc17 == 1);
    report_test("GFX-17", "Valid input event retrieval from kernel queue", p17, rc17);

    /* 18. SYS_GET_EVENT: NULL event pointer */
    int rc18 = sys_get_event(NULL);
    report_test("GFX-18", "SYS_GET_EVENT rejection of NULL event buffer", rc18 == -14, rc18);

    /* 19. SYS_GET_EVENT: Kernel pointer rejection */
    int rc19 = sys_get_event((input_event_t*)0xFFFF800000000000ULL);
    report_test("GFX-19", "SYS_GET_EVENT rejection of kernel address buffer", rc19 == -14, rc19);

    println("\n=======================================================");
    printf("  GRAPHICS SECURITY SUMMARY: %d / %d TESTS PASSED\n", g_tests_passed, g_tests_total);
    println("=======================================================");

    return (g_tests_passed == g_tests_total) ? 0 : 1;
}
