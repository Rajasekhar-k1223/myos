#include "libelsea64.h"

int main(int argc, char* argv[]) {
    println("=================================================");
    println("      ELSEA OS TCP Server (x86_64 Userspace)    ");
    println("=================================================");

    int listen_port = 8088;
    if (argc >= 2) {
        listen_port = 0;
        const char* p = argv[1];
        while (*p >= '0' && *p <= '9') {
            listen_port = listen_port * 10 + (*p - '0');
            p++;
        }
    }

    printf("[TCPSERVER] Listening on port: %d\n", listen_port);

    int s = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) {
        printf("[TCPSERVER] Error: failed to create socket (err %d)\n", s);
        sys_exit(1);
    }

    int reuse = 1;
    sys_setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)listen_port);
    sin.sin_addr.s_addr = INADDR_ANY;

    int ret = sys_bind(s, (struct sockaddr*)&sin, sizeof(sin));
    if (ret < 0) {
        printf("[TCPSERVER] Error: bind failed (err %d)\n", ret);
        sys_close(s);
        sys_exit(1);
    }

    ret = sys_listen(s, 5);
    if (ret < 0) {
        printf("[TCPSERVER] Error: listen failed (err %d)\n", ret);
        sys_close(s);
        sys_exit(1);
    }
    println("[TCPSERVER] Listening for incoming connections...");

    /* Accept one connection for verification */
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int client_s = sys_accept(s, (struct sockaddr*)&client_addr, &client_len);
    if (client_s < 0) {
        printf("[TCPSERVER] Error: accept failed (err %d)\n", client_s);
        sys_close(s);
        sys_exit(1);
    }

    printf("[TCPSERVER] Accepted client connection on fd=%d (Client port: %d)\n",
           client_s, ntohs(client_addr.sin_port));

    char rx_buf[256];
    long n = sys_recv(client_s, rx_buf, sizeof(rx_buf) - 1, 0);
    if (n > 0) {
        rx_buf[n] = '\0';
        printf("[TCPSERVER] Received %d bytes: '%s'\n", (int)n, rx_buf);
    }

    const char* resp = "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nHello from ELSEA OS TCP Server!\r\n";
    sys_send(client_s, resp, strlen(resp), 0);
    println("[TCPSERVER] Sent greeting response.");

    sys_shutdown(client_s, SHUT_RDWR);
    sys_close(client_s);
    sys_close(s);
    println("[TCPSERVER] Sockets closed cleanly. Exiting.");
    sys_exit(0);
    return 0;
}
