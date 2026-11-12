#include "libelsea64.h"

int main(int argc, char* argv[]) {
    println("=================================================");
    println("      ELSEA OS UDP Server (x86_64 Userspace)    ");
    println("=================================================");

    int port = 9099;
    if (argc >= 2) {
        port = 0;
        const char* p = argv[1];
        while (*p >= '0' && *p <= '9') {
            port = port * 10 + (*p - '0');
            p++;
        }
    }

    printf("[UDPSERVER] Binding UDP server to port: %d\n", port);

    int s = sys_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) {
        printf("[UDPSERVER] Error: failed to create socket (err %d)\n", s);
        sys_exit(1);
    }

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)port);
    sin.sin_addr.s_addr = INADDR_ANY;

    int ret = sys_bind(s, (struct sockaddr*)&sin, sizeof(sin));
    if (ret < 0) {
        printf("[UDPSERVER] Error: bind failed (err %d)\n", ret);
        sys_close(s);
        sys_exit(1);
    }

    println("[UDPSERVER] Bound successfully. Waiting for datagram...");

    /* Set 2 second timeout so server doesn't hang forever */
    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    sys_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    char rx_buf[256];
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    long n = sys_recvfrom(s, rx_buf, sizeof(rx_buf) - 1, 0,
                          (struct sockaddr*)&client_addr, &client_len);
    if (n > 0) {
        rx_buf[n] = '\0';
        printf("[UDPSERVER] Received %d bytes from client (port %d): '%s'\n",
               (int)n, ntohs(client_addr.sin_port), rx_buf);

        /* Echo back */
        sys_sendto(s, rx_buf, (size_t)n, 0, (struct sockaddr*)&client_addr, client_len);
        println("[UDPSERVER] Echoed datagram back to client.");
    } else {
        println("[UDPSERVER] Timeout waiting for datagram.");
    }

    sys_close(s);
    println("[UDPSERVER] Socket closed. Exiting cleanly.");
    sys_exit(0);
    return 0;
}
