#ifndef ELSEA_X86_64_SOCKET64_H
#define ELSEA_X86_64_SOCKET64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "net_device.h"
#include "udp64.h"
#include "tcp64.h"

/* ──────────────────────────────────────────────────────────────────────────
   Standard POSIX / BSD Socket Constants & Types
   ────────────────────────────────────────────────────────────────────────── */

#define AF_UNSPEC          0
#define AF_INET            2

#define SOCK_STREAM        1
#define SOCK_DGRAM         2
#define SOCK_NONBLOCK      0x0800

#define IPPROTO_IP         0
#define IPPROTO_TCP        6
#define IPPROTO_UDP        17

#define SOL_SOCKET         1

#define SO_DEBUG           1
#define SO_REUSEADDR       2
#define SO_TYPE            3
#define SO_ERROR           4
#define SO_DONTROUTE       5
#define SO_BROADCAST       6
#define SO_SNDBUF          7
#define SO_RCVBUF          8
#define SO_KEEPALIVE       9
#define SO_OOBINLINE       10
#define SO_RCVTIMEO        20
#define SO_SNDTIMEO        21

#define SHUT_RD            0
#define SHUT_WR            1
#define SHUT_RDWR          2

#define POLLIN             0x0001
#define POLLPRI            0x0002
#define POLLOUT            0x0004
#define POLLERR            0x0008
#define POLLHUP            0x0010
#define POLLNVAL           0x0020

#define INADDR_ANY         0x00000000UL
#define INADDR_BROADCAST   0xFFFFFFFFUL
#define INADDR_LOOPBACK    0x7F000001UL

typedef uint16_t sa_family_t;
typedef uint16_t in_port_t;
typedef uint32_t in_addr_t;
typedef uint32_t socklen_t;

struct in_addr {
    in_addr_t s_addr;
};

struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

struct sockaddr_in {
    sa_family_t    sin_family;  /* AF_INET */
    in_port_t      sin_port;    /* Port (network byte order) */
    struct in_addr sin_addr;    /* Address (network byte order) */
    uint8_t        sin_zero[8]; /* Zero padding */
};

typedef unsigned long nfds_t;

struct pollfd {
    int   fd;
    short events;
    short revents;
};

struct timeval {
    int64_t tv_sec;
    int64_t tv_usec;
};

/* ──────────────────────────────────────────────────────────────────────────
   Internal Socket Abstraction & Data Structures
   ────────────────────────────────────────────────────────────────────────── */

#define SOCKET_MAX              32
#define SOCKET_UDP_QUEUE_MAX    8
#define SOCKET_MAX_PAYLOAD      1472

typedef enum {
    SOCK_STATE_CLOSED = 0,
    SOCK_STATE_INIT,
    SOCK_STATE_BOUND,
    SOCK_STATE_LISTENING,
    SOCK_STATE_CONNECTING,
    SOCK_STATE_CONNECTED,
    SOCK_STATE_DISCONNECTING
} socket_state_t;

typedef struct {
    uint8_t  src_ip[4];
    uint16_t src_port;
    size_t   len;
    uint8_t  data[SOCKET_MAX_PAYLOAD];
} udp_packet_entry_t;

typedef struct socket64 {
    int             id;             /* Global socket index */
    bool            in_use;
    uint32_t        owner_pid;      /* Owner process ID */
    int             domain;         /* AF_INET */
    int             type;           /* SOCK_STREAM or SOCK_DGRAM */
    int             protocol;       /* IPPROTO_TCP or IPPROTO_UDP */

    uint8_t         local_ip[4];
    uint16_t        local_port;
    uint8_t         remote_ip[4];
    uint16_t        remote_port;

    socket_state_t  state;
    int             error_code;     /* SO_ERROR */

    bool            nonblocking;    /* Non-blocking I/O */
    uint32_t        rcv_timeout_ms; /* SO_RCVTIMEO (0 = infinite) */
    uint32_t        snd_timeout_ms; /* SO_SNDTIMEO (0 = infinite) */
    uint32_t        rcv_buf_size;   /* SO_RCVBUF */
    uint32_t        snd_buf_size;   /* SO_SNDBUF */
    bool            reuse_addr;     /* SO_REUSEADDR */

    /* Protocol Backends */
    int             tcp_conn_id;    /* TCB slot if TCP (-1 if none) */
    udp_endpoint_t* udp_ep;         /* Bound UDP endpoint if UDP */

    /* UDP Datagram Queue (preserves datagram boundaries) */
    udp_packet_entry_t udp_queue[SOCKET_UDP_QUEUE_MAX];
    int             udp_queue_head;
    int             udp_queue_tail;
    int             udp_queue_count;

    /* Accept backlog for TCP listeners */
    int             backlog_ids[4];
    int             backlog_count;
} socket64_t;

typedef struct {
    uint32_t sockets_created;
    uint32_t sockets_closed;
    uint32_t tcp_sockets;
    uint32_t udp_sockets;
    uint32_t binds;
    uint32_t connects;
    uint32_t listens;
    uint32_t accepts;
    uint32_t sends;
    uint32_t recvs;
    uint32_t dropped_udp_overflow;
} socket_stats_t;

/* ──────────────────────────────────────────────────────────────────────────
   Socket Lifecycle API (Internal Kernel Signatures)
   ────────────────────────────────────────────────────────────────────────── */

void        socket64_init(void);
int         socket64_create(int domain, int type, int protocol);
int         socket64_bind(int sock_id, const struct sockaddr* addr, socklen_t addrlen);
int         socket64_listen(int sock_id, int backlog);
int         socket64_accept(int sock_id, struct sockaddr* addr, socklen_t* addrlen);
int         socket64_connect(int sock_id, const struct sockaddr* addr, socklen_t addrlen);
int         socket64_send(int sock_id, const void* buf, size_t len, int flags);
int         socket64_recv(int sock_id, void* buf, size_t len, int flags);
int         socket64_sendto(int sock_id, const void* buf, size_t len, int flags,
                            const struct sockaddr* dest_addr, socklen_t addrlen);
int         socket64_recvfrom(int sock_id, void* buf, size_t len, int flags,
                              struct sockaddr* src_addr, socklen_t* addrlen);
int         socket64_shutdown(int sock_id, int how);
int         socket64_close(int sock_id);
int         socket64_getsockname(int sock_id, struct sockaddr* addr, socklen_t* addrlen);
int         socket64_getpeername(int sock_id, struct sockaddr* addr, socklen_t* addrlen);
int         socket64_getsockopt(int sock_id, int level, int optname, void* optval, socklen_t* optlen);
int         socket64_setsockopt(int sock_id, int level, int optname, const void* optval, socklen_t optlen);
int         socket64_poll(int sock_id, short events, short* revents);

typedef struct {
    int      id;
    uint32_t pid;
    int      domain;
    int      type;
    int      protocol;
    int      state;
    uint8_t  local_ip[4];
    uint16_t local_port;
    uint8_t  remote_ip[4];
    uint16_t remote_port;
    uint64_t tx_bytes;
    uint64_t rx_bytes;
} net_conn_info_t;

socket64_t* socket64_get(int sock_id);
int         socket64_get_connections(net_conn_info_t* conns, int max_conns);
void        socket64_close_all_for_pid(uint32_t pid);
void        socket64_get_stats(socket_stats_t* stats);
void        socket64_print_stats(void);
void        socket64_test(void);

#endif /* ELSEA_X86_64_SOCKET64_H */
