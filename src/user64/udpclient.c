#include "libelsea64.h"

int main(int argc, char* argv[]) {
    println("=================================================");
    println("      ELSEA OS UDP Client (x86_64 Userspace)    ");
    println("=================================================");

    const char* server_ip = "10.0.2.2";
    int server_port = 9099;

    if (argc >= 2) {
        server_ip = argv[1];
    }
    if (argc >= 3) {
        server_port = 0;
        const char* p = argv[2];
        while (*p >= '0' && *p <= '9') {
            server_port = server_port * 10 + (*p - '0');
            p++;
        }
    }

    printf("[UDPCLIENT] Target: %s:%d\n", server_ip, server_port);

    int s = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) {
        printf("[UDPCLIENT] Error: failed to create socket (err %d)\n", s);
        sys_exit(1);
    }

    struct timeval tv;
    tv.tv_sec = 3;
    tv.tv_usec = 0;
    sys_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)server_port);
    if (!inet_aton(server_ip, &sin.sin_addr)) {
        printf("[UDPCLIENT] Error: invalid IP '%s'\n", server_ip);
        sys_close(s);
        sys_exit(1);
    }

    const char* ping_msg = "ELSEA UDP Ping from User Space";
    size_t ping_len = strlen(ping_msg);
    long sent = sys_sendto(s, ping_msg, ping_len, 0, (struct sockaddr*)&sin, sizeof(sin));
    printf("[UDPCLIENT] Transmitted %d bytes datagram.\n", (int)sent);

    char rx_buf[256];
    struct sockaddr_in reply_addr;
    socklen_t reply_len = sizeof(reply_addr);
    long n = sys_recvfrom(s, rx_buf, sizeof(rx_buf) - 1, 0,
                          (struct sockaddr*)&reply_addr, &reply_len);
    if (n > 0) {
        rx_buf[n] = '\0';
        printf("[UDPCLIENT] Received echo response (%d bytes): '%s'\n", (int)n, rx_buf);
    } else {
        println("[UDPCLIENT] No response received (timeout/expected in mock).");
    }

    sys_close(s);
    println("[UDPCLIENT] Socket closed. Exiting cleanly.");
    sys_exit(0);
    return 0;
}
