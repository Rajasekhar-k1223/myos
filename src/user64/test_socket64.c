#include "libelsea64.h"

static void test_assert(bool cond, const char* name) {
    if (cond) {
        printf("  [PASS] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        sys_exit(1);
    }
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    println("=================================================");
    println("  ELSEA OS User-Space Socket Verification Suite ");
    println("=================================================");

    /* Subtest 1: socket creation and error handling */
    int bad_s1 = sys_socket(99, SOCK_STREAM, 0);
    test_assert(bad_s1 < 0, "socket() invalid address family fails");

    int bad_s2 = sys_socket(AF_INET, 99, 0);
    test_assert(bad_s2 < 0, "socket() invalid socket type fails");

    int tcp_s = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    test_assert(tcp_s >= 3, "socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) succeeds");

    int udp_s = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    test_assert(udp_s >= 3 && udp_s != tcp_s, "socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP) succeeds");

    /* Subtest 2: getsockopt / setsockopt */
    int sock_type = 0;
    socklen_t optlen = sizeof(sock_type);
    int ret = sys_getsockopt(tcp_s, SOL_SOCKET, SO_TYPE, &sock_type, &optlen);
    test_assert(ret == 0 && sock_type == SOCK_STREAM, "getsockopt(SO_TYPE) returns SOCK_STREAM");

    int reuse = 1;
    ret = sys_setsockopt(tcp_s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    test_assert(ret == 0, "setsockopt(SO_REUSEADDR) succeeds");

    int rcvbuf = 16384;
    ret = sys_setsockopt(tcp_s, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
    test_assert(ret == 0, "setsockopt(SO_RCVBUF) succeeds");

    int get_rcvbuf = 0;
    optlen = sizeof(get_rcvbuf);
    ret = sys_getsockopt(tcp_s, SOL_SOCKET, SO_RCVBUF, &get_rcvbuf, &optlen);
    test_assert(ret == 0 && get_rcvbuf == 16384, "getsockopt(SO_RCVBUF) matches set value");

    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 500000;
    ret = sys_setsockopt(udp_s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    test_assert(ret == 0, "setsockopt(SO_RCVTIMEO) succeeds");

    /* Subtest 3: bind and port collision */
    struct sockaddr_in sin1;
    memset(&sin1, 0, sizeof(sin1));
    sin1.sin_family = AF_INET;
    sin1.sin_port = htons(7788);
    sin1.sin_addr.s_addr = INADDR_ANY;

    ret = sys_bind(udp_s, (struct sockaddr*)&sin1, sizeof(sin1));
    test_assert(ret == 0, "bind() UDP socket to port 7788 succeeds");

    int udp_s2 = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    ret = sys_bind(udp_s2, (struct sockaddr*)&sin1, sizeof(sin1));
    test_assert(ret < 0, "bind() port collision on UDP 7788 rejected");
    sys_close(udp_s2);

    /* Subtest 4: getsockname */
    struct sockaddr_in gname;
    socklen_t glen = sizeof(gname);
    ret = sys_getsockname(udp_s, (struct sockaddr*)&gname, &glen);
    test_assert(ret == 0 && ntohs(gname.sin_port) == 7788, "getsockname() verifies bound port");

    /* Subtest 5: poll() with timeout */
    struct pollfd pfd;
    pfd.fd = udp_s;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int p_res = sys_poll(&pfd, 1, 50);
    test_assert(p_res == 0 && pfd.revents == 0, "poll() on empty socket times out cleanly");

    /* Subtest 6: UDP loopback sendto and recvfrom */
    int udp_cli = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in target;
    memset(&target, 0, sizeof(target));
    target.sin_family = AF_INET;
    target.sin_port = htons(7788);
    target.sin_addr.s_addr = htonl(0x7F000001); /* 127.0.0.1 */

    const char* datagram = "Userspace Loopback Datagram 123";
    long s_bytes = sys_sendto(udp_cli, datagram, strlen(datagram), 0,
                              (struct sockaddr*)&target, sizeof(target));
    test_assert(s_bytes == (long)strlen(datagram), "sendto() loopback datagram succeeds");

    /* Check poll again: now udp_s should be POLLIN ready */
    pfd.fd = udp_s;
    pfd.events = POLLIN;
    pfd.revents = 0;
    p_res = sys_poll(&pfd, 1, 100);
    test_assert(p_res > 0 && (pfd.revents & POLLIN), "poll() detects POLLIN on received datagram");

    char rx_buf[128];
    struct sockaddr_in sender;
    socklen_t sender_len = sizeof(sender);
    long r_bytes = sys_recvfrom(udp_s, rx_buf, sizeof(rx_buf) - 1, 0,
                                (struct sockaddr*)&sender, &sender_len);
    test_assert(r_bytes == (long)strlen(datagram), "recvfrom() receives exact datagram length");
    if (r_bytes > 0) {
        rx_buf[r_bytes] = '\0';
        test_assert(strcmp(rx_buf, datagram) == 0, "recvfrom() payload matches transmitted bytes");
    }

    /* Subtest 7: cleanup and error handling */
    sys_close(udp_cli);
    sys_close(udp_s);
    sys_close(tcp_s);

    int bad_close = sys_close(tcp_s);
    test_assert(bad_close < 0, "close() on already closed descriptor fails (-EBADF)");

    int bad_send = (int)sys_send(tcp_s, "abc", 3, 0);
    test_assert(bad_send < 0, "send() on closed descriptor fails (-EBADF)");

    println("-------------------------------------------------");
    println("[TEST_SOCKET64] ALL USER-SPACE SOCKET TESTS PASSED");
    println("=================================================");

    sys_exit(0);
    return 0;
}
