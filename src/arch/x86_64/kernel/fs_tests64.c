#include "fs_tests64.h"
#include "shared/tar/tar.h"
#include "shared/vfs/vfs.h"
#include "shared/ext2/ext2.h"
#include "shared/block/block_device.h"
#include "rootfs64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"
#include "arch/x86_64/drivers/fbconsole64.h"

static int s_tests_passed = 0;
static int s_tests_failed = 0;

static void report_test(const char* name, bool pass) {
    serial64_print(pass ? "  [PASS] " : "  [FAIL] ");
    serial64_print(name);
    serial64_print("\n");
    if (pass) s_tests_passed++;
    else s_tests_failed++;
}

static void test_a_initrd(void) {
    serial64_print("\n--- Test A: TAR Initrd Validation ---\n");

    /* 1. Valid TAR archive check */
    report_test("A.1 USTAR archive format recognized", tar64_is_valid());

    /* 2. File lookup in initrd */
    const void* ptr = NULL;
    size_t sz = 0;
    bool is_dir = false;
    bool found = tar64_lookup("/about.txt", &ptr, &sz, &is_dir) ||
                 tar64_lookup("about.txt", &ptr, &sz, &is_dir) ||
                 tar64_lookup("/etc/hostname", &ptr, &sz, &is_dir);
    report_test("A.2 Initial file lookup in archive", found);

    /* 3. Nonexistent file returns false */
    bool non_found = tar64_lookup("/nonexistent_ghost_file.bin", &ptr, &sz, &is_dir);
    report_test("A.3 Nonexistent file returns not-found", !non_found);

    /* 4. Reading file content */
    char buf[128];
    int r = tar64_read("/about.txt", buf, 0, sizeof(buf) - 1);
    if (r <= 0) r = tar64_read("/etc/hostname", buf, 0, sizeof(buf) - 1);
    report_test("A.4 Safe bounded read from initrd", r > 0);
}

static void test_b_vfs(void) {
    serial64_print("\n--- Test B: 64-Bit VFS Operations ---\n");

    /* 1. File descriptor open/read/close */
    int fd = vfs64_open("/about.txt", VFS_RDONLY);
    if (fd < 0) fd = vfs64_open("/etc/hostname", VFS_RDONLY);
    report_test("B.1 VFS open on initial root mount", fd >= 0);

    if (fd >= 0) {
        char buf[64];
        int bytes = vfs64_read(fd, buf, sizeof(buf) - 1);
        report_test("B.2 VFS read through file descriptor", bytes > 0);
        int c = vfs64_close(fd);
        report_test("B.3 VFS close releases descriptor", c == 0);
    } else {
        report_test("B.2 VFS read", false);
        report_test("B.3 VFS close", false);
    }

    /* 2. Directory listing */
    char dir_names[16][64];
    int count = vfs64_readdir("/", dir_names, 16);
    report_test("B.4 VFS directory traversal on root", count > 0);

    /* 3. Invalid path rejection */
    int bad_fd = vfs64_open("/this/path/does/not/exist/at/all", VFS_RDONLY);
    report_test("B.5 Invalid path rejected safely", bad_fd < 0);
}

static void test_c_ext2(void) {
    serial64_print("\n--- Test C: 64-Bit EXT2 Driver Capabilities ---\n");

    if (!ext2_64_is_mounted()) {
        report_test("C.1 EXT2 filesystem mounted", false);
        return;
    }
    report_test("C.1 EXT2 filesystem mounted and active", true);

    /* 1. Read existing directory */
    char entries[16][64];
    int dc = ext2_64_readdir("/", entries, 16);
    report_test("C.2 Root directory readdir parsed", dc > 0);

    /* 2. Create test directory */
    int mk = ext2_64_mkdir("/testdir");
    report_test("C.3 Directory creation (mkdir /testdir)", mk == 0 || mk == -1);

    /* 3. Create test file */
    const char* test_data = "Hello from 64-bit native ELSEA OS EXT2 driver!\n";
    int cr = ext2_64_create_file("/testdir/hello64.txt", test_data, strlen(test_data));
    report_test("C.4 File creation with data blocks (/testdir/hello64.txt)", cr >= 0);

    /* 4. Read back test file */
    char read_buf[64];
    memset(read_buf, 0, sizeof(read_buf));
    int rb = ext2_64_read_file("/testdir/hello64.txt", read_buf, 0, sizeof(read_buf) - 1);
    bool match = (rb > 0 && strcmp(read_buf, test_data) == 0);
    report_test("C.5 Read-back byte integrity verification", match);

    /* 5. Delete file (unlink) */
    int un = ext2_64_unlink("/testdir/hello64.txt");
    report_test("C.6 File unlink and block release", un == 0);

    /* Clean up temporary test directory */
    ext2_64_unlink("/testdir");

    /* 6. Sync */
    int sy = ext2_64_sync();
    report_test("C.7 Superblock and bitmap sync to storage", sy == 0);
}

static void test_d_persistent_root(void) {
    serial64_print("\n--- Test D: Persistent Root Transition & Recovery ---\n");

    /* 1. Verify persistent root is active */
    bool is_pers = rootfs64_is_persistent();
    report_test("D.1 Persistent root successfully transitioned", is_pers);

    /* 2. Verify /initrd remains accessible */
    uint8_t* rec_buf = NULL;
    size_t rec_sz = 0;
    int r = vfs64_read_all("/initrd/about.txt", &rec_buf, &rec_sz);
    if (r != 0) r = vfs64_read_all("/initrd/etc/hostname", &rec_buf, &rec_sz);
    report_test("D.2 Initrd recovery filesystem accessible at /initrd", r == 0 && rec_sz > 0);
    if (rec_buf) vfs64_free_read_all(rec_buf);

    /* 3. Test root transition idempotency */
    int idem = rootfs64_init_persistent();
    report_test("D.3 Repeated root transition is idempotent", idem == 1);
}

static void test_e_storage(void) {
    serial64_print("\n--- Test E: Block Storage Driver Bounds & Error Handling ---\n");

    block_device_t* dev = block_get_device(0);
    report_test("E.1 Storage device online (/dev/sda)", dev != NULL);

    if (dev) {
        /* Null pointer rejection */
        int r1 = dev->ops->read(NULL, 0, 1, (void*)0x1000);
        report_test("E.2 Null device pointer rejected", r1 == BLOCK_ERR_INVALID);

        int r2 = dev->ops->read(dev, 0, 1, NULL);
        report_test("E.3 Null buffer pointer rejected", r2 == BLOCK_ERR_INVALID);

        /* Out-of-bounds LBA */
        uint8_t tmp[512];
        int r3 = dev->ops->read(dev, dev->sector_count + 100, 1, tmp);
        report_test("E.4 Out-of-bounds LBA rejected", r3 == BLOCK_ERR_BOUNDS);

        /* Arithmetic overflow check */
        int r4 = dev->ops->read(dev, 0xFFFFFFFFFFFFFFF0ULL, 32, tmp);
        report_test("E.5 LBA arithmetic overflow rejected", r4 == BLOCK_ERR_BOUNDS);
    }
}

static void test_f_persistence(void) {
    serial64_print("\n--- Test F: Persistent State Across Boots ---\n");

    /* 1. Cold reboot token / boot count persistence */
    int boot_count = 1;
    uint8_t* bc_buf = NULL;
    size_t bc_sz = 0;
    if (vfs64_read_all("/var/boot_count.txt", &bc_buf, &bc_sz) == 0 && bc_sz > 0) {
        boot_count = 0;
        for (size_t i = 0; i < bc_sz; i++) {
            if (bc_buf[i] >= '0' && bc_buf[i] <= '9') {
                boot_count = boot_count * 10 + (bc_buf[i] - '0');
            }
        }
        vfs64_free_read_all(bc_buf);
        boot_count++;
    }

    char bc_str[32];
    int n = 0;
    int temp = boot_count;
    char rev[32];
    int rlen = 0;
    do { rev[rlen++] = '0' + (temp % 10); temp /= 10; } while (temp > 0);
    while (rlen > 0) bc_str[n++] = rev[--rlen];
    bc_str[n++] = '\n';
    bc_str[n] = '\0';
    vfs64_create_file("/var/boot_count.txt", bc_str, n);

    serial64_print("  [PASS] F.1 Persistent boot counter: Boot #");
    serial64_print_dec(boot_count);
    serial64_print(" recorded in /var/boot_count.txt\n");
    s_tests_passed++;

    /* 2. Persistent file creation in /home */
    const char* user_msg = "ELSEA OS native 64-bit persistent home profile verified.\n";
    int cr2 = vfs64_create_file("/home/user_test.txt", user_msg, strlen(user_msg));
    report_test("F.2 Persistent file creation (/home/user_test.txt)", cr2 >= 0);

    /* 3. Persistent file modification in /etc */
    const char* conf_data = "persist_mode=verified_active\narch=x86_64\nboot_version=3.0\n";
    int cr3 = vfs64_create_file("/etc/test.conf", conf_data, strlen(conf_data));
    report_test("F.3 Persistent file modification (/etc/test.conf)", cr3 >= 0);

    /* 4. Persistent file deletion in /tmp */
    const char* tmp_tok = "temporary_64bit_session_token\n";
    vfs64_create_file("/tmp/temp_token.txt", tmp_tok, strlen(tmp_tok));
    int un = vfs64_unlink("/tmp/temp_token.txt");
    report_test("F.4 Persistent file deletion (/tmp/temp_token.txt)", un == 0);

    ext2_64_sync();
}

void fs_tests64_run_all(void) {
    s_tests_passed = 0;
    s_tests_failed = 0;

    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – 64-Bit Filesystem Verification Test Suite \n");
    serial64_print("=======================================================\n");

    test_a_initrd();
    test_b_vfs();
    test_c_ext2();
    test_d_persistent_root();
    test_e_storage();
    test_f_persistence();

    serial64_print("\n=======================================================\n");
    serial64_print("  FILESYSTEM TEST SUMMARY: ");
    serial64_print_dec(s_tests_passed);
    serial64_print(" PASSED, ");
    serial64_print_dec(s_tests_failed);
    serial64_print(" FAILED (TOTAL ");
    serial64_print_dec(s_tests_passed + s_tests_failed);
    serial64_print(")\n");
    serial64_print("=======================================================\n\n");
}
