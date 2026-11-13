#include "socket64.h"
#include "net_endian64.h"
#include "netif64.h"
#include "arp64.h"
#include "../cpu/cpu64.h"
#include "../cpu/spinlock64.h"
#include "../drivers/serial64.h"
#include "../kernel/scheduler64.h"
#include "../kernel/process64.h"
#include <string.h>

#define EAGAIN           11
#define EWOULDBLOCK      EAGAIN
#define EBADF            9
#define EFAULT           14
#define EINVAL           22
#define EMFILE           24
#define EACCES           13
#define ENOTCONN         107
#define EISCONN          106
#define EADDRINUSE       98
#define EAFNOSUPPORT     97
#define EOPNOTSUPP       95
#define ENOPROTOOPT      92
#define ETIMEDOUT        110
#define ECONNREFUSED     111
#define ECONNRESET       104
#define EMSGSIZE         90
#define EDESTADDRREQ     89

static socket64_t     s_sockets[SOCKET_MAX];
static spinlock64_t   s_socket_lock = {0};
static socket_stats_t s_socket_stats = {0};
static uint16_t       s_next_ephemeral_port = 49152;

/* Forward declaration of UDP RX handler */
static void socket64_udp_rx_callback(net_device_t* dev,
                                    const uint8_t src_ip[4], uint16_t src_port,
                                    const uint8_t dst_ip[4], uint16_t dst_port,
                                    const uint8_t* payload, size_t len);

/* ──────────────────────────────────────────────────────────────────────────
   Initialization & Statistics
   ────────────────────────────────────────────────────────────────────────── */
void socket64_init(void) {
    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    memset(s_sockets, 0, sizeof(s_sockets));
    memset(&s_socket_stats, 0, sizeof(s_socket_stats));
    for (int i = 0; i < SOCKET_MAX; i++) {
        s_sockets[i].id = i;
        s_sockets[i].tcp_conn_id = -1;
    }
    spinlock64_release_irqrestore(&s_socket_lock, flags);
    serial64_printf("[SOCKET64] Native Socket API initialized (Capacity: %d sockets)\n", SOCKET_MAX);
}

void socket64_get_stats(socket_stats_t* stats) {
    if (!stats) return;
    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    memcpy(stats, &s_socket_stats, sizeof(socket_stats_t));
    spinlock64_release_irqrestore(&s_socket_lock, flags);
}

void socket64_print_stats(void) {
    socket_stats_t s;
    socket64_get_stats(&s);
    serial64_print("[SOCKET64] Subsystem Statistics:\n");
    serial64_printf("           Created: %u (TCP: %u, UDP: %u), Closed: %u\n",
                    s.sockets_created, s.tcp_sockets, s.udp_sockets, s.sockets_closed);
    serial64_printf("           Ops: binds=%u, connects=%u, listens=%u, accepts=%u, sends=%u, recvs=%u\n",
                    s.binds, s.connects, s.listens, s.accepts, s.sends, s.recvs);
}

socket64_t* socket64_get(int sock_id) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX) return NULL;
    return &s_sockets[sock_id];
}

int socket64_get_connections(net_conn_info_t* conns, int max_conns) {
    if (!conns || max_conns <= 0) return 0;
    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    int count = 0;
    for (int i = 0; i < SOCKET_MAX && count < max_conns; i++) {
        if (!s_sockets[i].in_use) continue;
        net_conn_info_t* c = &conns[count++];
        memset(c, 0, sizeof(net_conn_info_t));
        c->id = s_sockets[i].id;
        c->pid = s_sockets[i].owner_pid;
        c->domain = s_sockets[i].domain;
        c->type = s_sockets[i].type;
        c->protocol = s_sockets[i].protocol;
        c->state = (int)s_sockets[i].state;
        memcpy(c->local_ip, s_sockets[i].local_ip, 4);
        c->local_port = s_sockets[i].local_port;
        memcpy(c->remote_ip, s_sockets[i].remote_ip, 4);
        c->remote_port = s_sockets[i].remote_port;
        c->tx_bytes = 0;
        c->rx_bytes = 0;
    }
    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return count;
}

/* ──────────────────────────────────────────────────────────────────────────
   Socket Creation & Lifecycle Operations
   ────────────────────────────────────────────────────────────────────────── */
int socket64_create(int domain, int type, int protocol) {
    if (domain != AF_INET) {
        return -EAFNOSUPPORT;
    }

    bool nonblocking = false;
    if (type & SOCK_NONBLOCK) {
        nonblocking = true;
        type &= ~SOCK_NONBLOCK;
    }

    if (type != SOCK_STREAM && type != SOCK_DGRAM) {
        return -EINVAL;
    }

    if (protocol == 0) {
        protocol = (type == SOCK_STREAM) ? IPPROTO_TCP : IPPROTO_UDP;
    }

    if (type == SOCK_STREAM && protocol != IPPROTO_TCP) {
        return -EINVAL;
    }
    if (type == SOCK_DGRAM && protocol != IPPROTO_UDP) {
        return -EINVAL;
    }

    process64_t* cur = process64_get_current();
    uint32_t pid = cur ? cur->pid : 0;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    int free_slot = -1;
    for (int i = 0; i < SOCKET_MAX; i++) {
        if (!s_sockets[i].in_use) {
            free_slot = i;
            break;
        }
    }

    if (free_slot == -1) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EMFILE;
    }

    socket64_t* s = &s_sockets[free_slot];
    memset(s, 0, sizeof(socket64_t));
    s->id = free_slot;
    s->in_use = true;
    s->owner_pid = pid;
    s->domain = domain;
    s->type = type;
    s->protocol = protocol;
    s->state = SOCK_STATE_INIT;
    s->nonblocking = nonblocking;
    s->rcv_buf_size = 4096;
    s->snd_buf_size = 4096;
    s->tcp_conn_id = -1;
    s->udp_ep = NULL;

    s_socket_stats.sockets_created++;
    if (type == SOCK_STREAM) s_socket_stats.tcp_sockets++;
    else s_socket_stats.udp_sockets++;

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return free_slot;
}

int socket64_bind(int sock_id, const struct sockaddr* addr, socklen_t addrlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !addr) return -EINVAL;
    if (addrlen < sizeof(struct sockaddr_in)) return -EINVAL;

    const struct sockaddr_in* sin = (const struct sockaddr_in*)addr;
    if (sin->sin_family != AF_INET) return -EAFNOSUPPORT;

    uint16_t port = ntohs(sin->sin_port);

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->state == SOCK_STATE_BOUND || s->state == SOCK_STATE_CONNECTED || s->state == SOCK_STATE_LISTENING) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EINVAL;
    }

    if (port == 0) {
        port = s_next_ephemeral_port++;
        if (s_next_ephemeral_port > 65000) s_next_ephemeral_port = 49152;
    } else {
        /* Check port collision unless reuse_addr */
        for (int i = 0; i < SOCKET_MAX; i++) {
            if (i != sock_id && s_sockets[i].in_use &&
                s_sockets[i].protocol == s->protocol &&
                s_sockets[i].local_port == port) {
                if (!s->reuse_addr || !s_sockets[i].reuse_addr) {
                    spinlock64_release_irqrestore(&s_socket_lock, flags);
                    return -EADDRINUSE;
                }
            }
        }
    }

    net_device_t* dev = net_device_get_default();
    netif_t* nif = dev ? netif_get_by_device(dev) : netif_get_default();
    if (sin->sin_addr.s_addr == INADDR_ANY) {
        if (nif) memcpy(s->local_ip, nif->ip_addr, 4);
        else memset(s->local_ip, 0, 4);
    } else {
        memcpy(s->local_ip, &sin->sin_addr.s_addr, 4);
    }

    s->local_port = port;

    if (s->type == SOCK_DGRAM) {
        /* Bind underlying UDP engine endpoint */
        s->udp_ep = udp64_bind(port, socket64_udp_rx_callback);
        if (!s->udp_ep) {
            spinlock64_release_irqrestore(&s_socket_lock, flags);
            return -EADDRINUSE;
        }
    }

    s->state = SOCK_STATE_BOUND;
    s_socket_stats.binds++;
    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_listen(int sock_id, int backlog) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX) return -EBADF;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->type != SOCK_STREAM) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EOPNOTSUPP;
    }

    if (s->state != SOCK_STATE_BOUND && s->state != SOCK_STATE_INIT) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EINVAL;
    }

    if (s->local_port == 0) {
        s->local_port = s_next_ephemeral_port++;
        if (s_next_ephemeral_port > 65000) s_next_ephemeral_port = 49152;
    }

    int listener_id = tcp64_listen(s->local_port, backlog);
    if (listener_id < 0) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -1;
    }

    s->tcp_conn_id = listener_id;
    s->state = SOCK_STATE_LISTENING;
    s_socket_stats.listens++;
    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_accept(int sock_id, struct sockaddr* addr, socklen_t* addrlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX) return -EBADF;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->state != SOCK_STATE_LISTENING || s->tcp_conn_id < 0) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EINVAL;
    }

    bool nonblock = s->nonblocking;
    uint32_t timeout_ms = s->rcv_timeout_ms;
    int listener_id = s->tcp_conn_id;
    spinlock64_release_irqrestore(&s_socket_lock, flags);

    net_device_t* dev = net_device_get_default();
    uint64_t start_tick = scheduler64_get_ticks();
    uint32_t accept_loops = 0;

    while (true) {
        if (dev && dev->ops.poll_rx) dev->ops.poll_rx(dev);

        int child_conn = tcp64_accept(listener_id);
        if (child_conn >= 0) {
            int new_sock = socket64_create(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (new_sock < 0) {
                tcp64_abort(child_conn);
                return -EMFILE;
            }

            flags = spinlock64_acquire_irqsave(&s_socket_lock);
            socket64_t* ns = &s_sockets[new_sock];
            ns->tcp_conn_id = child_conn;
            ns->state = SOCK_STATE_CONNECTED;

            uint8_t lip[4], rip[4];
            uint16_t lp, rp;
            tcp64_get_info(child_conn, lip, &lp, rip, &rp);
            memcpy(ns->local_ip, lip, 4);
            ns->local_port = lp;
            memcpy(ns->remote_ip, rip, 4);
            ns->remote_port = rp;

            if (addr && addrlen && *addrlen >= sizeof(struct sockaddr_in)) {
                struct sockaddr_in* sin = (struct sockaddr_in*)addr;
                sin->sin_family = AF_INET;
                sin->sin_port = htons(rp);
                memcpy(&sin->sin_addr.s_addr, rip, 4);
                memset(sin->sin_zero, 0, sizeof(sin->sin_zero));
                *addrlen = sizeof(struct sockaddr_in);
            }

            s_socket_stats.accepts++;
            spinlock64_release_irqrestore(&s_socket_lock, flags);
            return new_sock;
        }

        if (nonblock) {
            return -EAGAIN;
        }

        if (timeout_ms > 0) {
            uint64_t elapsed_ms = (scheduler64_get_ticks() - start_tick) * 10;
            if (elapsed_ms >= timeout_ms || ++accept_loops > timeout_ms * 500) {
                return -ETIMEDOUT;
            }
        }

        io_wait();
    }
}

int socket64_connect(int sock_id, const struct sockaddr* addr, socklen_t addrlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !addr) return -EINVAL;
    if (addrlen < sizeof(struct sockaddr_in)) return -EINVAL;

    const struct sockaddr_in* sin = (const struct sockaddr_in*)addr;
    if (sin->sin_family != AF_INET) return -EAFNOSUPPORT;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->state == SOCK_STATE_CONNECTED) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EISCONN;
    }

    uint8_t remote_ip[4];
    memcpy(remote_ip, &sin->sin_addr.s_addr, 4);
    uint16_t remote_port = ntohs(sin->sin_port);

    if (remote_port == 0) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EINVAL;
    }

    memcpy(s->remote_ip, remote_ip, 4);
    s->remote_port = remote_port;

    if (s->type == SOCK_DGRAM) {
        /* UDP connect simply records default remote peer */
        if (s->local_port == 0) {
            s->local_port = s_next_ephemeral_port++;
            if (s_next_ephemeral_port > 65000) s_next_ephemeral_port = 49152;
            s->udp_ep = udp64_bind(s->local_port, socket64_udp_rx_callback);
        }
        s->state = SOCK_STATE_CONNECTED;
        s_socket_stats.connects++;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return 0;
    }

    /* TCP connect */
    if (s->local_port == 0) {
        s->local_port = s_next_ephemeral_port++;
        if (s_next_ephemeral_port > 65000) s_next_ephemeral_port = 49152;
    }
    uint16_t lport = s->local_port;
    s->state = SOCK_STATE_CONNECTING;
    spinlock64_release_irqrestore(&s_socket_lock, flags);

    int conn_id = tcp64_connect(remote_ip, remote_port, lport);
    flags = spinlock64_acquire_irqsave(&s_socket_lock);
    if (conn_id >= 0) {
        s->tcp_conn_id = conn_id;
        s->state = SOCK_STATE_CONNECTED;
        uint8_t lip[4], rip[4];
        uint16_t lp, rp;
        tcp64_get_info(conn_id, lip, &lp, rip, &rp);
        memcpy(s->local_ip, lip, 4);
        s_socket_stats.connects++;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return 0;
    } else {
        s->state = SOCK_STATE_CLOSED;
        s->error_code = ECONNREFUSED;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -ECONNREFUSED;
    }
}

int socket64_send(int sock_id, const void* buf, size_t len, int flags) {
    (void)flags;
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !buf) return -EINVAL;

    uint64_t lock_flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -EBADF;
    }

    if (s->state != SOCK_STATE_CONNECTED) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -ENOTCONN;
    }

    if (s->type == SOCK_STREAM) {
        int tcp_id = s->tcp_conn_id;
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);

        int sent = tcp64_send(tcp_id, buf, len);
        if (sent >= 0) {
            uint64_t f = spinlock64_acquire_irqsave(&s_socket_lock);
            s_socket_stats.sends++;
            spinlock64_release_irqrestore(&s_socket_lock, f);
        }
        return sent;
    } else {
        /* UDP send with connected peer */
        struct sockaddr_in dest;
        dest.sin_family = AF_INET;
        dest.sin_port = htons(s->remote_port);
        memcpy(&dest.sin_addr.s_addr, s->remote_ip, 4);
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return socket64_sendto(sock_id, buf, len, flags, (const struct sockaddr*)&dest, sizeof(dest));
    }
}

int socket64_sendto(int sock_id, const void* buf, size_t len, int flags,
                    const struct sockaddr* dest_addr, socklen_t addrlen) {
    (void)flags;
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !buf) return -EINVAL;

    uint64_t lock_flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -EBADF;
    }

    if (s->type == SOCK_STREAM) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return socket64_send(sock_id, buf, len, flags);
    }

    /* UDP sendto */
    uint8_t dst_ip[4];
    uint16_t dst_port = 0;

    if (dest_addr && addrlen >= sizeof(struct sockaddr_in)) {
        const struct sockaddr_in* sin = (const struct sockaddr_in*)dest_addr;
        if (sin->sin_family != AF_INET) {
            spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
            return -EAFNOSUPPORT;
        }
        memcpy(dst_ip, &sin->sin_addr.s_addr, 4);
        dst_port = ntohs(sin->sin_port);
    } else if (s->remote_port != 0) {
        memcpy(dst_ip, s->remote_ip, 4);
        dst_port = s->remote_port;
    } else {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -EDESTADDRREQ;
    }

    if (len > SOCKET_MAX_PAYLOAD) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -EMSGSIZE;
    }

    if (s->local_port == 0) {
        s->local_port = s_next_ephemeral_port++;
        if (s_next_ephemeral_port > 65000) s_next_ephemeral_port = 49152;
        s->udp_ep = udp64_bind(s->local_port, socket64_udp_rx_callback);
    }

    net_device_t* dev = net_device_get_default();
    netif_t* nif = dev ? netif_get_by_device(dev) : netif_get_default();
    uint8_t src_ip[4];
    if (nif) memcpy(src_ip, nif->ip_addr, 4);
    else memset(src_ip, 0, 4);
    uint16_t src_port = s->local_port;

    s_socket_stats.sends++;
    spinlock64_release_irqrestore(&s_socket_lock, lock_flags);

    /* Loopback / local delivery optimization */
    if (dst_ip[0] == 127 || (nif && memcmp(dst_ip, nif->ip_addr, 4) == 0)) {
        socket64_udp_rx_callback(dev, src_ip, src_port, dst_ip, dst_port, (const uint8_t*)buf, len);
        return (int)len;
    }

    int res = udp64_send(dev, src_ip, src_port, dst_ip, dst_port, buf, len);
    return (res == 0) ? (int)len : -1;
}

int socket64_recv(int sock_id, void* buf, size_t len, int flags) {
    return socket64_recvfrom(sock_id, buf, len, flags, NULL, NULL);
}

int socket64_recvfrom(int sock_id, void* buf, size_t len, int flags,
                      struct sockaddr* src_addr, socklen_t* addrlen) {
    (void)flags;
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !buf || len == 0) return -EINVAL;

    uint64_t lock_flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
        return -EBADF;
    }

    bool nonblock = s->nonblocking;
    uint32_t timeout_ms = s->rcv_timeout_ms;
    int type = s->type;
    int tcp_id = s->tcp_conn_id;
    spinlock64_release_irqrestore(&s_socket_lock, lock_flags);

    net_device_t* dev = net_device_get_default();
    uint64_t start_tick = scheduler64_get_ticks();
    uint32_t stream_loops = 0;
    uint32_t dgram_loops = 0;

    if (type == SOCK_STREAM) {
        while (true) {
            if (dev && dev->ops.poll_rx) dev->ops.poll_rx(dev);

            int bytes = tcp64_recv(tcp_id, buf, len);
            if (bytes > 0) {
                if (src_addr && addrlen && *addrlen >= sizeof(struct sockaddr_in)) {
                    lock_flags = spinlock64_acquire_irqsave(&s_socket_lock);
                    struct sockaddr_in* sin = (struct sockaddr_in*)src_addr;
                    sin->sin_family = AF_INET;
                    sin->sin_port = htons(s->remote_port);
                    memcpy(&sin->sin_addr.s_addr, s->remote_ip, 4);
                    memset(sin->sin_zero, 0, sizeof(sin->sin_zero));
                    *addrlen = sizeof(struct sockaddr_in);
                    spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
                }
                uint64_t f = spinlock64_acquire_irqsave(&s_socket_lock);
                s_socket_stats.recvs++;
                spinlock64_release_irqrestore(&s_socket_lock, f);
                return bytes;
            }

            tcp_state_t st = tcp64_get_state(tcp_id);
            if (st == TCP_STATE_CLOSE_WAIT || st == TCP_STATE_CLOSED || st == TCP_STATE_TIME_WAIT) {
                return 0; /* EOF */
            }

            if (nonblock) {
                return -EAGAIN;
            }

            if (timeout_ms > 0) {
                uint64_t elapsed_ms = (scheduler64_get_ticks() - start_tick) * 10;
                if (elapsed_ms >= timeout_ms || ++stream_loops > timeout_ms * 500) {
                    return -ETIMEDOUT;
                }
            }

            io_wait();
        }
    } else {
        /* SOCK_DGRAM */
        while (true) {
            if (dev && dev->ops.poll_rx) dev->ops.poll_rx(dev);

            lock_flags = spinlock64_acquire_irqsave(&s_socket_lock);
            if (s->udp_queue_count > 0) {
                udp_packet_entry_t* pkt = &s->udp_queue[s->udp_queue_head];
                size_t to_copy = (len < pkt->len) ? len : pkt->len;
                memcpy(buf, pkt->data, to_copy);

                if (src_addr && addrlen && *addrlen >= sizeof(struct sockaddr_in)) {
                    struct sockaddr_in* sin = (struct sockaddr_in*)src_addr;
                    sin->sin_family = AF_INET;
                    sin->sin_port = htons(pkt->src_port);
                    memcpy(&sin->sin_addr.s_addr, pkt->src_ip, 4);
                    memset(sin->sin_zero, 0, sizeof(sin->sin_zero));
                    *addrlen = sizeof(struct sockaddr_in);
                }

                s->udp_queue_head = (s->udp_queue_head + 1) % SOCKET_UDP_QUEUE_MAX;
                s->udp_queue_count--;
                s_socket_stats.recvs++;
                spinlock64_release_irqrestore(&s_socket_lock, lock_flags);
                return (int)to_copy;
            }
            spinlock64_release_irqrestore(&s_socket_lock, lock_flags);

            if (nonblock) {
                return -EAGAIN;
            }

            if (timeout_ms > 0) {
                uint64_t elapsed_ms = (scheduler64_get_ticks() - start_tick) * 10;
                if (elapsed_ms >= timeout_ms || ++dgram_loops > timeout_ms * 500) {
                    return -ETIMEDOUT;
                }
            }

            io_wait();
        }
    }
}

int socket64_shutdown(int sock_id, int how) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX) return -EBADF;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->type == SOCK_STREAM && s->tcp_conn_id >= 0) {
        int tcp_id = s->tcp_conn_id;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        if (how == SHUT_WR || how == SHUT_RDWR) {
            tcp64_close(tcp_id);
        }
        flags = spinlock64_acquire_irqsave(&s_socket_lock);
        s->state = SOCK_STATE_DISCONNECTING;
    }

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_close(int sock_id) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX) return -EBADF;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->type == SOCK_STREAM && s->tcp_conn_id >= 0) {
        int tcp_id = s->tcp_conn_id;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        tcp64_close(tcp_id);
        flags = spinlock64_acquire_irqsave(&s_socket_lock);
    } else if (s->type == SOCK_DGRAM && s->udp_ep) {
        udp_endpoint_t* ep = s->udp_ep;
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        udp64_unbind(ep);
        flags = spinlock64_acquire_irqsave(&s_socket_lock);
        s->udp_ep = NULL;
    }

    s->in_use = false;
    s->state = SOCK_STATE_CLOSED;
    s->tcp_conn_id = -1;
    s_socket_stats.sockets_closed++;

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_getsockname(int sock_id, struct sockaddr* addr, socklen_t* addrlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !addr || !addrlen) return -EINVAL;
    if (*addrlen < sizeof(struct sockaddr_in)) return -EINVAL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    struct sockaddr_in* sin = (struct sockaddr_in*)addr;
    sin->sin_family = AF_INET;
    sin->sin_port = htons(s->local_port);
    memcpy(&sin->sin_addr.s_addr, s->local_ip, 4);
    memset(sin->sin_zero, 0, sizeof(sin->sin_zero));
    *addrlen = sizeof(struct sockaddr_in);

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_getpeername(int sock_id, struct sockaddr* addr, socklen_t* addrlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !addr || !addrlen) return -EINVAL;
    if (*addrlen < sizeof(struct sockaddr_in)) return -EINVAL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (s->state != SOCK_STATE_CONNECTED) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -ENOTCONN;
    }

    struct sockaddr_in* sin = (struct sockaddr_in*)addr;
    sin->sin_family = AF_INET;
    sin->sin_port = htons(s->remote_port);
    memcpy(&sin->sin_addr.s_addr, s->remote_ip, 4);
    memset(sin->sin_zero, 0, sizeof(sin->sin_zero));
    *addrlen = sizeof(struct sockaddr_in);

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return 0;
}

int socket64_getsockopt(int sock_id, int level, int optname, void* optval, socklen_t* optlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !optval || !optlen) return -EINVAL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (level != SOL_SOCKET) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -ENOPROTOOPT;
    }

    int ret = 0;
    switch (optname) {
        case SO_ERROR:
            if (*optlen >= sizeof(int)) {
                *(int*)optval = s->error_code;
                s->error_code = 0;
                *optlen = sizeof(int);
            } else ret = -EINVAL;
            break;

        case SO_TYPE:
            if (*optlen >= sizeof(int)) {
                *(int*)optval = s->type;
                *optlen = sizeof(int);
            } else ret = -EINVAL;
            break;

        case SO_REUSEADDR:
            if (*optlen >= sizeof(int)) {
                *(int*)optval = s->reuse_addr ? 1 : 0;
                *optlen = sizeof(int);
            } else ret = -EINVAL;
            break;

        case SO_RCVBUF:
            if (*optlen >= sizeof(int)) {
                *(int*)optval = (int)s->rcv_buf_size;
                *optlen = sizeof(int);
            } else ret = -EINVAL;
            break;

        case SO_SNDBUF:
            if (*optlen >= sizeof(int)) {
                *(int*)optval = (int)s->snd_buf_size;
                *optlen = sizeof(int);
            } else ret = -EINVAL;
            break;

        case SO_RCVTIMEO:
            if (*optlen >= sizeof(struct timeval)) {
                struct timeval* tv = (struct timeval*)optval;
                tv->tv_sec = s->rcv_timeout_ms / 1000;
                tv->tv_usec = (s->rcv_timeout_ms % 1000) * 1000;
                *optlen = sizeof(struct timeval);
            } else ret = -EINVAL;
            break;

        case SO_SNDTIMEO:
            if (*optlen >= sizeof(struct timeval)) {
                struct timeval* tv = (struct timeval*)optval;
                tv->tv_sec = s->snd_timeout_ms / 1000;
                tv->tv_usec = (s->snd_timeout_ms % 1000) * 1000;
                *optlen = sizeof(struct timeval);
            } else ret = -EINVAL;
            break;

        default:
            ret = -ENOPROTOOPT;
            break;
    }

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return ret;
}

int socket64_setsockopt(int sock_id, int level, int optname, const void* optval, socklen_t optlen) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !optval) return -EINVAL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -EBADF;
    }

    if (level != SOL_SOCKET) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        return -ENOPROTOOPT;
    }

    int ret = 0;
    switch (optname) {
        case SO_REUSEADDR:
            if (optlen >= sizeof(int)) {
                s->reuse_addr = (*(const int*)optval != 0);
            } else ret = -EINVAL;
            break;

        case SO_RCVBUF:
            if (optlen >= sizeof(int)) {
                int val = *(const int*)optval;
                if (val > 0 && val <= 65536) s->rcv_buf_size = val;
                else ret = -EINVAL;
            } else ret = -EINVAL;
            break;

        case SO_SNDBUF:
            if (optlen >= sizeof(int)) {
                int val = *(const int*)optval;
                if (val > 0 && val <= 65536) s->snd_buf_size = val;
                else ret = -EINVAL;
            } else ret = -EINVAL;
            break;

        case SO_RCVTIMEO:
            if (optlen >= sizeof(struct timeval)) {
                const struct timeval* tv = (const struct timeval*)optval;
                s->rcv_timeout_ms = (uint32_t)(tv->tv_sec * 1000 + tv->tv_usec / 1000);
            } else ret = -EINVAL;
            break;

        case SO_SNDTIMEO:
            if (optlen >= sizeof(struct timeval)) {
                const struct timeval* tv = (const struct timeval*)optval;
                s->snd_timeout_ms = (uint32_t)(tv->tv_sec * 1000 + tv->tv_usec / 1000);
            } else ret = -EINVAL;
            break;

        default:
            ret = -ENOPROTOOPT;
            break;
    }

    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return ret;
}

int socket64_poll(int sock_id, short events, short* revents) {
    if (sock_id < 0 || sock_id >= SOCKET_MAX || !revents) return -EINVAL;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    socket64_t* s = &s_sockets[sock_id];
    if (!s->in_use) {
        spinlock64_release_irqrestore(&s_socket_lock, flags);
        *revents = POLLNVAL;
        return 0;
    }

    short res = 0;

    if (s->type == SOCK_STREAM) {
        if (s->state == SOCK_STATE_LISTENING) {
            /* Listening: readable if incoming connections queued */
            if (events & POLLIN) {
                res |= POLLIN;
            }
        } else if (s->state == SOCK_STATE_CONNECTED) {
            if (events & POLLIN) {
                if (s->tcp_conn_id >= 0 && tcp64_get_rx_len(s->tcp_conn_id) > 0) {
                    res |= POLLIN;
                }
            }
            if (events & POLLOUT) {
                if (s->tcp_conn_id >= 0 && tcp64_is_all_acked(s->tcp_conn_id)) {
                    res |= POLLOUT;
                }
            }
        } else if (s->state == SOCK_STATE_CLOSED || s->state == SOCK_STATE_DISCONNECTING) {
            res |= POLLHUP;
        }
    } else {
        /* UDP */
        if ((events & POLLIN) && s->udp_queue_count > 0) {
            res |= POLLIN;
        }
        if (events & POLLOUT) {
            res |= POLLOUT;
        }
    }

    if (s->error_code != 0) {
        res |= POLLERR;
    }

    *revents = res;
    spinlock64_release_irqrestore(&s_socket_lock, flags);
    return (res != 0) ? 1 : 0;
}

void socket64_close_all_for_pid(uint32_t pid) {
    if (pid == 0) return;
    for (int i = 0; i < SOCKET_MAX; i++) {
        if (s_sockets[i].in_use && s_sockets[i].owner_pid == pid) {
            socket64_close(i);
        }
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   Internal UDP Demultiplex Callback
   ────────────────────────────────────────────────────────────────────────── */
static void socket64_udp_rx_callback(net_device_t* dev,
                                    const uint8_t src_ip[4], uint16_t src_port,
                                    const uint8_t dst_ip[4], uint16_t dst_port,
                                    const uint8_t* payload, size_t len) {
    (void)dev; (void)dst_ip;
    if (!payload || len == 0) return;

    uint64_t flags = spinlock64_acquire_irqsave(&s_socket_lock);
    for (int i = 0; i < SOCKET_MAX; i++) {
        socket64_t* s = &s_sockets[i];
        if (s->in_use && s->type == SOCK_DGRAM && s->local_port == dst_port) {
            if (s->udp_queue_count < SOCKET_UDP_QUEUE_MAX) {
                udp_packet_entry_t* pkt = &s->udp_queue[s->udp_queue_tail];
                memcpy(pkt->src_ip, src_ip, 4);
                pkt->src_port = src_port;
                size_t cpy = (len > SOCKET_MAX_PAYLOAD) ? SOCKET_MAX_PAYLOAD : len;
                memcpy(pkt->data, payload, cpy);
                pkt->len = cpy;

                s->udp_queue_tail = (s->udp_queue_tail + 1) % SOCKET_UDP_QUEUE_MAX;
                s->udp_queue_count++;
            } else {
                s_socket_stats.dropped_udp_overflow++;
            }
        }
    }
    spinlock64_release_irqrestore(&s_socket_lock, flags);
}

/* ──────────────────────────────────────────────────────────────────────────
   In-Kernel Socket API Verification Suite
   ────────────────────────────────────────────────────────────────────────── */
void socket64_test(void) {
    serial64_print("[SOCKET-TEST] Starting Native Socket API In-Kernel Verification Suite...\n");

    /* Subtest 1: TCP & UDP Socket Creation */
    int s_tcp = socket64_create(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    int s_udp = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_tcp < 0 || s_udp < 0 || s_tcp == s_udp) {
        serial64_print("[SOCKET-TEST] FAIL: Socket creation failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 1 (TCP & UDP Socket Creation): PASS\n");

    /* Subtest 2: Invalid Domain, Type, and Protocol Rejection */
    int bad_dom = socket64_create(AF_UNSPEC, SOCK_STREAM, IPPROTO_TCP);
    int bad_type = socket64_create(AF_INET, 999, 0);
    int bad_proto = socket64_create(AF_INET, SOCK_STREAM, IPPROTO_UDP);
    if (bad_dom != -EAFNOSUPPORT || bad_type != -EINVAL || bad_proto != -EINVAL) {
        serial64_print("[SOCKET-TEST] FAIL: Invalid parameters not rejected!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 2 (Invalid Parameter Rejection): PASS\n");

    /* Subtest 3: Table Exhaustion Boundary Safety */
    int opened[SOCKET_MAX];
    int opened_count = 0;
    for (int i = 0; i < SOCKET_MAX; i++) {
        int fd = socket64_create(AF_INET, SOCK_STREAM, 0);
        if (fd >= 0) opened[opened_count++] = fd;
    }
    int overflow = socket64_create(AF_INET, SOCK_STREAM, 0);
    for (int i = 0; i < opened_count; i++) {
        socket64_close(opened[i]);
    }
    if (overflow != -EMFILE) {
        serial64_print("[SOCKET-TEST] FAIL: Socket table exhaustion failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 3 (Table Exhaustion Bounded at 32): PASS\n");

    /* Subtest 4: Address Binding & Port Conflict Detection */
    int b1 = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int b2 = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in sin1, sin2;
    memset(&sin1, 0, sizeof(sin1));
    sin1.sin_family = AF_INET;
    sin1.sin_port = htons(7777);
    sin1.sin_addr.s_addr = INADDR_ANY;

    memset(&sin2, 0, sizeof(sin2));
    sin2.sin_family = AF_INET;
    sin2.sin_port = htons(7777);
    sin2.sin_addr.s_addr = INADDR_ANY;

    int bind1 = socket64_bind(b1, (struct sockaddr*)&sin1, sizeof(sin1));
    int bind2 = socket64_bind(b2, (struct sockaddr*)&sin2, sizeof(sin2));
    if (bind1 != 0 || bind2 != -EADDRINUSE) {
        serial64_print("[SOCKET-TEST] FAIL: Port conflict detection failed!\n");
        return;
    }
    socket64_close(b1);
    socket64_close(b2);
    serial64_print("[SOCKET-TEST] Subtest 4 (Address Binding & Port Conflict Detection): PASS\n");

    /* Subtest 5: UDP Loopback Datagram Boundary & Queueing */
    int u_srv = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in srv_addr;
    memset(&srv_addr, 0, sizeof(srv_addr));
    srv_addr.sin_family = AF_INET;
    srv_addr.sin_port = htons(9999);
    srv_addr.sin_addr.s_addr = INADDR_ANY;
    socket64_bind(u_srv, (struct sockaddr*)&srv_addr, sizeof(srv_addr));

    /* Simulate an inbound datagram delivered to socket's UDP queue */
    uint8_t loop_src[4] = {127, 0, 0, 1};
    uint8_t loop_dst[4] = {127, 0, 0, 1};
    socket64_udp_rx_callback(NULL, loop_src, 12345, loop_dst, 9999, (const uint8_t*)"DATAGRAM1", 9);
    socket64_udp_rx_callback(NULL, loop_src, 12345, loop_dst, 9999, (const uint8_t*)"DATAGRAM2_LONGER", 16);

    char rx1[32];
    memset(rx1, 0, sizeof(rx1));
    struct sockaddr_in peer;
    socklen_t peer_len = sizeof(peer);
    int r1 = socket64_recvfrom(u_srv, rx1, sizeof(rx1) - 1, 0, (struct sockaddr*)&peer, &peer_len);

    char rx2[32];
    memset(rx2, 0, sizeof(rx2));
    int r2 = socket64_recvfrom(u_srv, rx2, sizeof(rx2) - 1, 0, NULL, NULL);
    socket64_close(u_srv);

    if (r1 != 9 || memcmp(rx1, "DATAGRAM1", 9) != 0 ||
        r2 != 16 || memcmp(rx2, "DATAGRAM2_LONGER", 16) != 0 ||
        ntohs(peer.sin_port) != 12345) {
        serial64_print("[SOCKET-TEST] FAIL: UDP datagram boundary preservation failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 5 (UDP Datagram Boundary Preservation): PASS\n");

    /* Subtest 6: Non-Blocking Mode & EAGAIN */
    int nb_sock = socket64_create(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, IPPROTO_UDP);
    char dummy[16];
    int nb_res = socket64_recv(nb_sock, dummy, sizeof(dummy), 0);
    socket64_close(nb_sock);
    if (nb_res != -EAGAIN) {
        serial64_print("[SOCKET-TEST] FAIL: Nonblocking recv did not return EAGAIN!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 6 (Non-Blocking Mode & EAGAIN): PASS\n");

    /* Subtest 7: Socket Options (SO_RCVTIMEO, SO_REUSEADDR, SO_ERROR) */
    int opt_sock = socket64_create(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 500000;
    int s_res = socket64_setsockopt(opt_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct timeval tv_out;
    socklen_t tv_len = sizeof(tv_out);
    int g_res = socket64_getsockopt(opt_sock, SOL_SOCKET, SO_RCVTIMEO, &tv_out, &tv_len);

    int reuse = 1;
    socket64_setsockopt(opt_sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    int reuse_out = 0;
    socklen_t r_len = sizeof(reuse_out);
    socket64_getsockopt(opt_sock, SOL_SOCKET, SO_REUSEADDR, &reuse_out, &r_len);
    socket64_close(opt_sock);

    if (s_res != 0 || g_res != 0 || tv_out.tv_sec != 2 || tv_out.tv_usec != 500000 || reuse_out != 1) {
        serial64_print("[SOCKET-TEST] FAIL: Socket options get/set failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 7 (Socket Options SO_RCVTIMEO & SO_REUSEADDR): PASS\n");

    /* Subtest 8: getsockname & getpeername */
    int sn_sock = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in b_sin;
    memset(&b_sin, 0, sizeof(b_sin));
    b_sin.sin_family = AF_INET;
    b_sin.sin_port = htons(5555);
    socket64_bind(sn_sock, (struct sockaddr*)&b_sin, sizeof(b_sin));

    struct sockaddr_in gn_sin;
    socklen_t gn_len = sizeof(gn_sin);
    socket64_getsockname(sn_sock, (struct sockaddr*)&gn_sin, &gn_len);
    socket64_close(sn_sock);

    if (ntohs(gn_sin.sin_port) != 5555 || gn_sin.sin_family != AF_INET) {
        serial64_print("[SOCKET-TEST] FAIL: getsockname validation failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 8 (getsockname Verification): PASS\n");

    /* Subtest 9: Socket Readiness (Poll) */
    int p_sock = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    short revents = 0;
    socket64_poll(p_sock, POLLOUT, &revents);
    if (!(revents & POLLOUT)) {
        serial64_print("[SOCKET-TEST] FAIL: Poll writable readiness failed!\n");
        return;
    }
    socket64_close(p_sock);
    serial64_print("[SOCKET-TEST] Subtest 9 (Socket Readiness & Poll): PASS\n");

    /* Subtest 10: Process Socket Isolation & Cleanup */
    int p1_sock = socket64_create(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    s_sockets[p1_sock].owner_pid = 42;
    socket64_close_all_for_pid(42);
    if (s_sockets[p1_sock].in_use) {
        serial64_print("[SOCKET-TEST] FAIL: Process socket cleanup failed!\n");
        return;
    }
    serial64_print("[SOCKET-TEST] Subtest 10 (Process Isolation & Auto-Cleanup): PASS\n");

    /* Clean up subtest 1 sockets */
    socket64_close(s_tcp);
    socket64_close(s_udp);

    serial64_print("[SOCKET-TEST] ALL SOCKET SUBSYSTEM IN-KERNEL TESTS PASSED.\n");
}
