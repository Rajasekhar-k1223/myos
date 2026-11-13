#include "libelsea64.h"
#include <string.h>

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        printf("[TEST-SEC] PASS: %s\n", msg); \
    } else { \
        printf("[TEST-SEC] FAIL: %s (line %d)\n", msg, __LINE__); \
        return 1; \
    } \
} while(0)

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    printf("\n========================================================\n");
    printf("  ELSEA OS Sprint 6 Phase 9: Security Verification Suite \n");
    printf("========================================================\n");

    /* 1. Basic Syscall Credentials & UID Query */
    uint32_t uid = sys_getuid();
    TEST_ASSERT(uid == 0, "1. Process running with root credentials (UID 0)");

    /* 2. Forged & Invalid Descriptor Rejection */
    int res = sys_close(-1);
    TEST_ASSERT(res == -9, "2. sys_close(-1) rejected with -EBADF");
    res = sys_close(0);
    TEST_ASSERT(res == -9, "2b. sys_close(0) (stdin) protected from socket close");
    res = sys_close(32);
    TEST_ASSERT(res == -9, "2c. Out-of-bounds fd 32 rejected with -EBADF");

    /* 3. Socket Allocation & State Lifecycle */
    int sfd1 = sys_socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT(sfd1 >= 3, "3. Valid TCP stream socket allocation");
    int sfd2 = sys_socket(AF_INET, SOCK_DGRAM, 0);
    TEST_ASSERT(sfd2 >= 3 && sfd2 != sfd1, "3b. Valid UDP datagram socket allocation");

    /* 4. Double-Close & Stale Descriptor Rejection */
    res = sys_close(sfd1);
    TEST_ASSERT(res == 0, "4. sys_close(sfd1) succeeds");
    res = sys_close(sfd1);
    TEST_ASSERT(res == -9, "4b. Double close on sfd1 rejected with -EBADF");
    char dummy[16];
    res = sys_send(sfd1, dummy, sizeof(dummy), 0);
    TEST_ASSERT(res == -9, "4c. sys_send on closed descriptor rejected with -EBADF");
    res = sys_recv(sfd1, dummy, sizeof(dummy), 0);
    TEST_ASSERT(res == -9, "4d. sys_recv on closed descriptor rejected with -EBADF");
    sys_close(sfd2);

    /* 5. Memory Pointer Boundary Validation (-EFAULT) */
    int sfd = sys_socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT(sfd >= 3, "5. Allocated test socket for pointer validation");

    /* NULL pointers */
    res = sys_bind(sfd, NULL, sizeof(struct sockaddr_in));
    TEST_ASSERT(res == -14, "5b. sys_bind with NULL pointer rejected with -EFAULT");
    res = sys_connect(sfd, NULL, sizeof(struct sockaddr_in));
    TEST_ASSERT(res == -14, "5c. sys_connect with NULL pointer rejected with -EFAULT");
    res = sys_send(sfd, NULL, 64, 0);
    TEST_ASSERT(res == -14, "5d. sys_send with NULL buffer rejected with -EFAULT");
    res = sys_recv(sfd, NULL, 64, 0);
    TEST_ASSERT(res == -14, "5e. sys_recv with NULL buffer rejected with -EFAULT");

    /* Kernel space pointers (0xFFFF800000000000ULL) */
    const void* kptr = (const void*)0xFFFF800000000000ULL;
    res = sys_bind(sfd, (const struct sockaddr*)kptr, sizeof(struct sockaddr_in));
    TEST_ASSERT(res == -14, "5f. sys_bind with kernel pointer rejected with -EFAULT");
    res = sys_connect(sfd, (const struct sockaddr*)kptr, sizeof(struct sockaddr_in));
    TEST_ASSERT(res == -14, "5g. sys_connect with kernel pointer rejected with -EFAULT");
    res = sys_send(sfd, kptr, 64, 0);
    TEST_ASSERT(res == -14, "5h. sys_send with kernel pointer rejected with -EFAULT");
    res = sys_recv(sfd, (void*)kptr, 64, 0);
    TEST_ASSERT(res == -14, "5i. sys_recv with kernel pointer rejected with -EFAULT");

    /* Low memory / zero page pointers (0x10) */
    const void* low_ptr = (const void*)0x10ULL;
    res = sys_send(sfd, low_ptr, 64, 0);
    TEST_ASSERT(res == -14, "5j. sys_send with null-page pointer rejected with -EFAULT");

    /* 6. Buffer Bounds & Integer Overflow Prevention */
    res = sys_send(sfd, dummy, (size_t)-1, 0);
    TEST_ASSERT(res == -22, "6. sys_send with negative count (-1) rejected with -EINVAL");
    res = sys_recv(sfd, dummy, (size_t)-100, 0);
    TEST_ASSERT(res == -22, "6b. sys_recv with negative count (-100) rejected with -EINVAL");
    res = sys_send(sfd, dummy, 0x20000000, 0);
    TEST_ASSERT(res == -22, "6c. sys_send with oversized buffer (512MB) rejected with -EINVAL");

    sys_close(sfd);

    /* 7. Resource Exhaustion & Reclamation Test */
    int fds[32];
    int count = 0;
    for (int i = 0; i < 32; i++) {
        int fd = sys_socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
            fds[count++] = fd;
        } else {
            break;
        }
    }
    TEST_ASSERT(count > 0, "7. Allocated sockets up to table capacity");
    int overflow_sock = sys_socket(AF_INET, SOCK_DGRAM, 0);
    TEST_ASSERT(overflow_sock == -24 || overflow_sock == -1, "7b. Socket table overflow rejected with -EMFILE");
    /* Reclaim all allocated sockets */
    for (int i = 0; i < count; i++) {
        sys_close(fds[i]);
    }
    /* Verify reclamation allows subsequent socket allocation */
    int reclaim_sock = sys_socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT(reclaim_sock >= 3, "7c. Complete descriptor reclamation confirmed");
    sys_close(reclaim_sock);

    /* 8. Telemetry & Connection Monitor Audit */
    net_conn_info_t conns[32];
    int nconns = sys_net_get_conns(conns, 32);
    TEST_ASSERT(nconns >= 0, "8. Connection enumeration syscall SYS_NET_CONNS verified");

    /* 9. Interface Information Syscall Pointer Security */
    res = sys_net_get_info("eth0", (net_info_t*)kptr);
    TEST_ASSERT(res == -14, "9. SYS_NET_INFO rejection of kernel pointer (-EFAULT)");
    net_info_t info;
    res = sys_net_get_info("eth0", &info);
    TEST_ASSERT(res == 0, "9b. SYS_NET_INFO succeeds with valid user buffer");
    TEST_ASSERT(info.link_up, "9c. Verified interface link is UP");

    /* 10. Diagnostics Security Audit (ICMP & DNS) */
    net_ping_req_t ping_req;
    memset(&ping_req, 0, sizeof(ping_req));
    ping_req.target_ip[0] = 10; ping_req.target_ip[1] = 0; ping_req.target_ip[2] = 2; ping_req.target_ip[3] = 2;
    ping_req.count = 2;
    ping_req.timeout_ms = 1000;
    res = sys_net_ping(&ping_req);
    TEST_ASSERT(res == 0 && ping_req.loss_pct == 0, "10. In-kernel ping diagnostic verified");

    net_dns_req_t dns_req;
    memset(&dns_req, 0, sizeof(dns_req));
    strncpy(dns_req.domain, "example.com", sizeof(dns_req.domain) - 1);
    dns_req.timeout_ms = 2000;
    res = sys_net_dns_lookup(&dns_req);
    TEST_ASSERT(res == 0, "10b. In-kernel DNS lookup diagnostic verified");

    /* 11. Privilege Separation: Non-Root Unauthorized Configuration Rejection */
    printf("[TEST-SEC] Testing privilege boundary enforcement...\n");
    res = sys_setuid(1001); /* Drop privileges to unprivileged UID 1001 */
    TEST_ASSERT(res == 0, "11. Successfully dropped privileges to UID 1001");
    uint32_t new_uid = sys_getuid();
    TEST_ASSERT(new_uid == 1001, "11b. Verified current process UID is 1001");

    /* Attempt unprivileged network configuration */
    net_config_t bad_cfg;
    memset(&bad_cfg, 0, sizeof(bad_cfg));
    strncpy(bad_cfg.name, "eth0", sizeof(bad_cfg.name) - 1);
    bad_cfg.use_dhcp = false;
    bad_cfg.ip_addr[0] = 10; bad_cfg.ip_addr[1] = 0; bad_cfg.ip_addr[2] = 2; bad_cfg.ip_addr[3] = 99;
    res = sys_net_set_config(&bad_cfg);
    TEST_ASSERT(res == -1, "11c. Unauthorized SYS_NET_CONFIG rejected with -EPERM");

    /* Attempt unprivileged DHCP lease renewal */
    res = sys_net_dhcp_renew("eth0");
    TEST_ASSERT(res == -1, "11d. Unauthorized SYS_NET_DHCP_RENEW rejected with -EPERM");

    /* Attempt unprivileged privilege escalation back to root */
    res = sys_setuid(0);
    TEST_ASSERT(res == -1, "11e. Unauthorized privilege escalation back to UID 0 rejected with -1");

    printf("\n========================================================\n");
    printf("   ALL 11 SECURITY VERIFICATION SUBTESTS PASSED (100%%)   \n");
    printf("========================================================\n");
    return 0;
}
