#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <stddef.h>

#define SYS_CLOSE         5
#define SYS_SOCKET        24
#define SYS_BIND          25
#define SYS_LISTEN        26
#define SYS_ACCEPT        27
#define SYS_CONNECT       28
#define SYS_SEND          29
#define SYS_RECV          30
#define SYS_SENDTO        31
#define SYS_RECVFROM      32
#define SYS_SHUTDOWN      33
#define SYS_GETSOCKNAME   34
#define SYS_GETPEERNAME   35
#define SYS_GETSOCKOPT    36
#define SYS_SETSOCKOPT    37
#define SYS_POLL          38

static inline int64_t syscall1(uint64_t num, uint64_t a1) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall2(uint64_t num, uint64_t a1, uint64_t a2) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall3(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2), "d"(a3) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall4(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    int64_t ret;
    register uint64_t r10 __asm__("r10") = a4;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2), "d"(a3), "r"(r10) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall5(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    int64_t ret;
    register uint64_t r10 __asm__("r10") = a4;
    register uint64_t r8  __asm__("r8")  = a5;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall6(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    int64_t ret;
    register uint64_t r10 __asm__("r10") = a4;
    register uint64_t r8  __asm__("r8")  = a5;
    register uint64_t r9  __asm__("r9")  = a6;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
    return ret;
}

int socket(int domain, int type, int protocol) {
    return (int)syscall3(SYS_SOCKET, (uint64_t)domain, (uint64_t)type, (uint64_t)protocol);
}

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    return (int)syscall3(SYS_BIND, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int listen(int sockfd, int backlog) {
    return (int)syscall2(SYS_LISTEN, (uint64_t)sockfd, (uint64_t)backlog);
}

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_ACCEPT, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    return (int)syscall3(SYS_CONNECT, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

long send(int sockfd, const void *buf, size_t len, int flags) {
    return (long)syscall4(SYS_SEND, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len, (uint64_t)flags);
}

long recv(int sockfd, void *buf, size_t len, int flags) {
    return (long)syscall4(SYS_RECV, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len, (uint64_t)flags);
}

long sendto(int sockfd, const void *buf, size_t len, int flags,
            const struct sockaddr *dest_addr, socklen_t addrlen) {
    return (long)syscall6(SYS_SENDTO, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len,
                          (uint64_t)flags, (uint64_t)dest_addr, (uint64_t)addrlen);
}

long recvfrom(int sockfd, void *buf, size_t len, int flags,
              struct sockaddr *src_addr, socklen_t *addrlen) {
    return (long)syscall6(SYS_RECVFROM, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len,
                          (uint64_t)flags, (uint64_t)src_addr, (uint64_t)addrlen);
}

int shutdown(int sockfd, int how) {
    return (int)syscall2(SYS_SHUTDOWN, (uint64_t)sockfd, (uint64_t)how);
}

int getsockname(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_GETSOCKNAME, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int getpeername(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_GETPEERNAME, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen) {
    return (int)syscall5(SYS_GETSOCKOPT, (uint64_t)sockfd, (uint64_t)level, (uint64_t)optname,
                         (uint64_t)optval, (uint64_t)optlen);
}

int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen) {
    return (int)syscall5(SYS_SETSOCKOPT, (uint64_t)sockfd, (uint64_t)level, (uint64_t)optname,
                         (uint64_t)optval, (uint64_t)optlen);
}

int poll(struct pollfd *fds, nfds_t nfds, int timeout) {
    return (int)syscall3(SYS_POLL, (uint64_t)fds, (uint64_t)nfds, (uint64_t)timeout);
}

/* Inet helpers */
int inet_aton(const char *cp, struct in_addr *inp) {
    if (!cp || !inp) return 0;
    uint32_t val = 0;
    uint32_t parts[4];
    int part_idx = 0;

    while (*cp && part_idx < 4) {
        if (*cp >= '0' && *cp <= '9') {
            val = val * 10 + (*cp - '0');
            if (val > 255) return 0;
        } else if (*cp == '.') {
            parts[part_idx++] = val;
            val = 0;
        } else {
            return 0;
        }
        cp++;
    }
    if (part_idx != 3) return 0;
    parts[3] = val;

    inp->s_addr = (parts[0]) | (parts[1] << 8) | (parts[2] << 16) | (parts[3] << 24);
    return 1;
}

in_addr_t inet_addr(const char *cp) {
    struct in_addr in;
    if (inet_aton(cp, &in)) {
        return in.s_addr;
    }
    return INADDR_NONE;
}

char *inet_ntoa(struct in_addr in) {
    static char buf[16];
    uint8_t *b = (uint8_t*)&in.s_addr;
    int idx = 0;
    for (int i = 0; i < 4; i++) {
        uint8_t byte = b[i];
        if (byte >= 100) {
            buf[idx++] = '0' + (byte / 100);
            byte %= 100;
            buf[idx++] = '0' + (byte / 10);
            byte %= 10;
        } else if (byte >= 10) {
            buf[idx++] = '0' + (byte / 10);
            byte %= 10;
        }
        buf[idx++] = '0' + byte;
        if (i < 3) buf[idx++] = '.';
    }
    buf[idx] = '\0';
    return buf;
}

int inet_pton(int af, const char *src, void *dst) {
    if (af != AF_INET || !src || !dst) return 0;
    return inet_aton(src, (struct in_addr*)dst);
}

const char *inet_ntop(int af, const void *src, char *dst, socklen_t size) {
    if (af != AF_INET || !src || !dst || size < 16) return NULL;
    struct in_addr in;
    in.s_addr = *(const uint32_t*)src;
    char *res = inet_ntoa(in);
    for (int i = 0; res[i] && i < (int)size - 1; i++) {
        dst[i] = res[i];
        dst[i + 1] = '\0';
    }
    return dst;
}
