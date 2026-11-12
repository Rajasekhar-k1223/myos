#include "libelsea64.h"

int main(int argc, char* argv[]) {
    println("=================================================");
    println("      ELSEA OS TCP Client (x86_64 Userspace)    ");
    println("=================================================");

    const char* server_ip = "10.0.2.2";
    int server_port = 8088;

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

    printf("[TCPCLIENT] Target: %s:%d\n", server_ip, server_port);

    int s = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) {
        printf("[TCPCLIENT] Error: failed to create socket (err %d)\n", s);
        sys_exit(1);
    }
    printf("[TCPCLIENT] Socket created: fd=%d\n", s);

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)server_port);
    if (!inet_aton(server_ip, &sin.sin_addr)) {
        printf("[TCPCLIENT] Error: invalid IP address '%s'\n", server_ip);
        sys_close(s);
        sys_exit(1);
    }

    printf("[TCPCLIENT] Connecting to %s:%d...\n", server_ip, server_port);
    int ret = sys_connect(s, (struct sockaddr*)&sin, sizeof(sin));
    if (ret < 0) {
        printf("[TCPCLIENT] Connection failed (err %d)\n", ret);
        sys_close(s);
        sys_exit(1);
    }
    printf("[TCPCLIENT] Connected successfully to %s:%d!\n", server_ip, server_port);

    /* Transmit payload */
    const char* req = "GET / HTTP/1.0\r\nHost: elseaos\r\nUser-Agent: ELSEA-OS-Phase7\r\n\r\n";
    size_t req_len = strlen(req);
    long sent = sys_send(s, req, req_len, 0);
    printf("[TCPCLIENT] Sent %d bytes to server.\n", (int)sent);

    /* Receive response */
    char rx_buf[512];
    int total_rx = 0;
    while (1) {
        long n = sys_recv(s, rx_buf, sizeof(rx_buf) - 1, 0);
        if (n <= 0) break;
        rx_buf[n] = '\0';
        print(rx_buf);
        total_rx += (int)n;
        if (total_rx > 4096) break;
    }
    println("");
    printf("[TCPCLIENT] Total received: %d bytes.\n", total_rx);

    sys_shutdown(s, SHUT_RDWR);
    sys_close(s);
    println("[TCPCLIENT] Socket closed. Exiting cleanly.");
    sys_exit(0);
    return 0;
}
