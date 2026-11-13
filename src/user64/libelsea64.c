#include "libelsea64.h"
#include <stdarg.h>

static inline int64_t syscall0(uint64_t num) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall1(uint64_t num, uint64_t arg1) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall2(uint64_t num, uint64_t arg1, uint64_t arg2) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1), "S"(arg2) : "rcx", "r11", "memory");
    return ret;
}

static inline int64_t syscall3(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    int64_t ret;
    __asm__ volatile ("int $0x80" : "=a"(ret) : "a"(num), "D"(arg1), "S"(arg2), "d"(arg3) : "rcx", "r11", "memory");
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

void sys_exit(int code) {
    syscall1(SYS_EXIT, (uint64_t)code);
    while (1) {}
}

int64_t sys_write(int fd, const void* buf, size_t count) {
    return syscall3(SYS_WRITE, (uint64_t)fd, (uint64_t)buf, (uint64_t)count);
}

int64_t sys_read(int fd, void* buf, size_t count) {
    return syscall3(SYS_READ, (uint64_t)fd, (uint64_t)buf, (uint64_t)count);
}

int sys_open(const char* path, int flags) {
    return (int)syscall2(SYS_OPEN, (uint64_t)path, (uint64_t)flags);
}

int sys_close(int fd) {
    return (int)syscall1(SYS_CLOSE, (uint64_t)fd);
}

int64_t sys_seek(int fd, int64_t offset, int whence) {
    return syscall3(SYS_SEEK, (uint64_t)fd, (uint64_t)offset, (uint64_t)whence);
}

int sys_stat(const char* path, stat_t* st) {
    return (int)syscall2(SYS_STAT, (uint64_t)path, (uint64_t)st);
}

int sys_readdir(const char* path, int index, dirent_t* dent) {
    return (int)syscall3(SYS_READDIR, (uint64_t)path, (uint64_t)index, (uint64_t)dent);
}

int sys_create(const char* path, uint32_t mode) {
    return (int)syscall2(SYS_CREATE, (uint64_t)path, (uint64_t)mode);
}

int sys_unlink(const char* path) {
    return (int)syscall1(SYS_UNLINK, (uint64_t)path);
}

int sys_mkdir(const char* path) {
    return (int)syscall1(SYS_MKDIR, (uint64_t)path);
}

uint32_t sys_getpid(void) {
    return (uint32_t)syscall0(SYS_GETPID);
}

uint32_t sys_getppid(void) {
    return (uint32_t)syscall0(SYS_GETPPID);
}

void sys_yield(void) {
    syscall0(SYS_YIELD);
}

void sys_sleep(uint32_t ms) {
    syscall1(SYS_SLEEP, (uint64_t)ms);
}

int sys_wait(int pid, int* status) {
    return (int)syscall2(SYS_WAIT, (uint64_t)pid, (uint64_t)status);
}

int sys_exec(const char* path) {
    return (int)syscall1(SYS_EXEC, (uint64_t)path);
}

uint64_t sys_uptime(void) {
    return (uint64_t)syscall0(SYS_UPTIME);
}

void sys_clear(void) {
    syscall0(SYS_CLEAR);
}

int sys_ps(proc_info_t* buf, int max_entries) {
    return (int)syscall2(SYS_PS, (uint64_t)buf, (uint64_t)max_entries);
}

int sys_gfx_info(gfx_info_t* info) {
    return (int)syscall1(SYS_GFX_INFO, (uint64_t)info);
}

int sys_gfx_present(const gfx_present_t* req) {
    return (int)syscall1(SYS_GFX_PRESENT, (uint64_t)req);
}

int sys_get_event(input_event_t* ev) {
    return (int)syscall1(SYS_GET_EVENT, (uint64_t)ev);
}

/* Helpers */
size_t strlen(const char* s) {
    size_t len = 0;
    while (s && s[len]) len++;
    return len;
}

int strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

int strncmp(const char* s1, const char* s2, size_t n) {
    while (n && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) return 0;
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

char* strcpy(char* dest, const char* src) {
    char* ret = dest;
    while ((*dest++ = *src++)) {}
    return ret;
}

char* strncpy(char* dest, const char* src, size_t n) {
    char* ret = dest;
    while (n && (*dest++ = *src++)) n--;
    while (n--) *dest++ = '\0';
    return ret;
}

char* strcat(char* dest, const char* src) {
    char* ret = dest;
    while (*dest) dest++;
    while ((*dest++ = *src++)) {}
    return ret;
}

char* strchr(const char* s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    return (c == 0) ? (char*)s : 0;
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    if (c == 0) return (char*)s;
    return (char*)last;
}

void* memset(void* dest, int val, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    uint8_t byte_val = (uint8_t)val;

    while (len && ((uintptr_t)d & 7)) {
        *d++ = byte_val;
        len--;
    }

    if (len >= 8) {
        uint64_t qword_val = (uint64_t)byte_val;
        qword_val |= (qword_val << 8);
        qword_val |= (qword_val << 16);
        qword_val |= (qword_val << 32);

        uint64_t* qd = (uint64_t*)d;
        size_t qwords = len / 8;
        while (qwords--) {
            *qd++ = qword_val;
        }
        d = (uint8_t*)qd;
        len %= 8;
    }

    while (len--) {
        *d++ = byte_val;
    }
    return dest;
}

void* memcpy(void* dest, const void* src, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;

    if (len >= 8) {
        size_t qwords = len / 8;
        uint64_t* qd = (uint64_t*)d;
        const uint64_t* qs = (const uint64_t*)s;
        while (qwords--) {
            *qd++ = *qs++;
        }
        d = (uint8_t*)qd;
        s = (const uint8_t*)qs;
        len %= 8;
    }

    while (len--) {
        *d++ = *s++;
    }
    return dest;
}

void* memmove(void* dest, const void* src, size_t len) {
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;
    if (d < s) {
        while (len--) *d++ = *s++;
    } else {
        d += len;
        s += len;
        while (len--) *--d = *--s;
    }
    return dest;
}

int memcmp(const void* s1, const void* s2, size_t n) {
    const uint8_t* p1 = (const uint8_t*)s1;
    const uint8_t* p2 = (const uint8_t*)s2;
    while (n--) {
        if (*p1 != *p2) return *p1 - *p2;
        p1++;
        p2++;
    }
    return 0;
}

void print(const char* str) {
    if (!str) return;
    sys_write(1, str, strlen(str));
}

void println(const char* str) {
    print(str);
    print("\n");
}

static void print_number(int64_t num, int base) {
    char buf[32];
    int i = 0;
    bool neg = false;
    if (num < 0 && base == 10) {
        neg = true;
        num = -num;
    }
    uint64_t n = (uint64_t)num;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        while (n > 0) {
            int rem = n % base;
            buf[i++] = (rem < 10) ? ('0' + rem) : ('a' + rem - 10);
            n /= base;
        }
    }
    if (neg) buf[i++] = '-';
    char rev[32];
    for (int j = 0; j < i; j++) rev[j] = buf[i - 1 - j];
    rev[i] = '\0';
    print(rev);
}

void printf(const char* format, ...) {
    va_list args;
    va_start(args, format);

    while (*format) {
        if (*format == '%') {
            format++;
            bool left_align = false;
            int width = 0;

            if (*format == '-') {
                left_align = true;
                format++;
            }

            while (*format >= '0' && *format <= '9') {
                width = width * 10 + (*format - '0');
                format++;
            }

            if (*format == 's') {
                const char* s = va_arg(args, const char*);
                const char* str = s ? s : "(null)";
                int len = (int)strlen(str);
                if (left_align) {
                    print(str);
                    for (int p = len; p < width; p++) print(" ");
                } else {
                    for (int p = len; p < width; p++) print(" ");
                    print(str);
                }
            } else if (*format == 'd' || *format == 'i') {
                int d = va_arg(args, int);
                print_number(d, 10);
            } else if (*format == 'u') {
                uint32_t u = va_arg(args, uint32_t);
                print_number(u, 10);
            } else if (*format == 'x') {
                uint64_t x = va_arg(args, uint64_t);
                print("0x");
                print_number(x, 16);
            } else if (*format == 'c') {
                char c = (char)va_arg(args, int);
                char cb[2] = {c, '\0'};
                print(cb);
            } else if (*format == '%') {
                print("%");
            }
        } else {
            char cb[2] = {*format, '\0'};
            print(cb);
        }
        format++;
    }

    va_end(args);
}

/* ───────────────────────────────────────────────────────────────────────────
   Sprint 6 Phase 7: Sockets API User-Space Wrappers
   ─────────────────────────────────────────────────────────────────────────── */

int sys_socket(int domain, int type, int protocol) {
    return (int)syscall3(SYS_SOCKET, (uint64_t)domain, (uint64_t)type, (uint64_t)protocol);
}

int sys_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    return (int)syscall3(SYS_BIND, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int sys_listen(int sockfd, int backlog) {
    return (int)syscall2(SYS_LISTEN, (uint64_t)sockfd, (uint64_t)backlog);
}

int sys_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_ACCEPT, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int sys_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    return (int)syscall3(SYS_CONNECT, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

long sys_send(int sockfd, const void *buf, size_t len, int flags) {
    return (long)syscall4(SYS_SEND, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len, (uint64_t)flags);
}

long sys_recv(int sockfd, void *buf, size_t len, int flags) {
    return (long)syscall4(SYS_RECV, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len, (uint64_t)flags);
}

long sys_sendto(int sockfd, const void *buf, size_t len, int flags,
                const struct sockaddr *dest_addr, socklen_t addrlen) {
    return (long)syscall6(SYS_SENDTO, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len,
                          (uint64_t)flags, (uint64_t)dest_addr, (uint64_t)addrlen);
}

long sys_recvfrom(int sockfd, void *buf, size_t len, int flags,
                  struct sockaddr *src_addr, socklen_t *addrlen) {
    return (long)syscall6(SYS_RECVFROM, (uint64_t)sockfd, (uint64_t)buf, (uint64_t)len,
                          (uint64_t)flags, (uint64_t)src_addr, (uint64_t)addrlen);
}

int sys_shutdown(int sockfd, int how) {
    return (int)syscall2(SYS_SHUTDOWN, (uint64_t)sockfd, (uint64_t)how);
}

int sys_getsockname(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_GETSOCKNAME, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int sys_getpeername(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    return (int)syscall3(SYS_GETPEERNAME, (uint64_t)sockfd, (uint64_t)addr, (uint64_t)addrlen);
}

int sys_getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen) {
    return (int)syscall5(SYS_GETSOCKOPT, (uint64_t)sockfd, (uint64_t)level, (uint64_t)optname,
                         (uint64_t)optval, (uint64_t)optlen);
}

int sys_setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen) {
    return (int)syscall5(SYS_SETSOCKOPT, (uint64_t)sockfd, (uint64_t)level, (uint64_t)optname,
                         (uint64_t)optval, (uint64_t)optlen);
}

int sys_poll(struct pollfd *fds, nfds_t nfds, int timeout) {
    return (int)syscall3(SYS_POLL, (uint64_t)fds, (uint64_t)nfds, (uint64_t)timeout);
}

uint16_t htons(uint16_t val) {
    return (uint16_t)(((val & 0xFF) << 8) | ((val >> 8) & 0xFF));
}

uint16_t ntohs(uint16_t val) {
    return htons(val);
}

uint32_t htonl(uint32_t val) {
    return ((val & 0x000000FFU) << 24) |
           ((val & 0x0000FF00U) << 8)  |
           ((val & 0x00FF0000U) >> 8)  |
           ((val & 0xFF000000U) >> 24);
}

uint32_t ntohl(uint32_t val) {
    return htonl(val);
}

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

uint32_t inet_addr(const char *cp) {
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

/* ──────────────────────────────────────────────────────────────────────────
   Network Manager Syscalls & Configuration Helpers (Sprint 6 Phase 8)
   ────────────────────────────────────────────────────────────────────────── */

int sys_net_get_info(const char* ifname, net_info_t* info) {
    return (int)syscall2(SYS_NET_INFO, (uint64_t)ifname, (uint64_t)info);
}

int sys_net_set_config(const net_config_t* config) {
    return (int)syscall1(SYS_NET_CONFIG, (uint64_t)config);
}

int sys_net_ping(net_ping_req_t* req) {
    return (int)syscall1(SYS_NET_PING, (uint64_t)req);
}

int sys_net_dns_lookup(net_dns_req_t* req) {
    return (int)syscall1(SYS_NET_DNS_LOOKUP, (uint64_t)req);
}

int sys_net_get_conns(net_conn_info_t* conns, int max_conns) {
    return (int)syscall2(SYS_NET_CONNS, (uint64_t)conns, (uint64_t)max_conns);
}

int sys_net_dhcp_renew(const char* ifname) {
    return (int)syscall1(SYS_NET_DHCP_RENEW, (uint64_t)ifname);
}

int sys_setuid(uint32_t uid) {
    return (int)syscall1(SYS_SETUID, (uint64_t)uid);
}

uint32_t sys_getuid(void) {
    return (uint32_t)syscall0(SYS_GETUID);
}

static void parse_ip(const char* s, uint8_t out[4]) {
    struct in_addr in;
    if (inet_aton(s, &in)) {
        uint8_t* p = (uint8_t*)&in.s_addr;
        out[0] = p[0];
        out[1] = p[1];
        out[2] = p[2];
        out[3] = p[3];
    } else {
        memset(out, 0, 4);
    }
}

int net_config_load(const char* path, net_config_t* cfg) {
    if (!path || !cfg) return -1;
    memset(cfg, 0, sizeof(net_config_t));
    strncpy(cfg->name, "eth0", sizeof(cfg->name) - 1);
    cfg->use_dhcp = true; /* Default */

    int fd = sys_open(path, 0);
    if (fd < 0) return -1;

    char buf[512];
    int64_t n = sys_read(fd, buf, sizeof(buf) - 1);
    sys_close(fd);
    if (n <= 0) return -1;
    buf[n] = '\0';

    int version = 0;
    char* line = buf;
    while (*line) {
        char* next = strchr(line, '\n');
        if (next) *next = '\0';

        /* Skip comments and empty lines */
        while (*line == ' ' || *line == '\t') line++;
        if (*line != '#' && *line != '\0') {
            char* eq = strchr(line, '=');
            if (eq) {
                *eq = '\0';
                char* key = line;
                char* val = eq + 1;
                while (*val == ' ' || *val == '\t') val++;
                int vlen = (int)strlen(val);
                while (vlen > 0 && (val[vlen-1] == '\r' || val[vlen-1] == ' ' || val[vlen-1] == '\t')) {
                    val[--vlen] = '\0';
                }

                if (strcmp(key, "version") == 0) {
                    version = (int)(val[0] - '0');
                } else if (strcmp(key, "interface") == 0) {
                    strncpy(cfg->name, val, sizeof(cfg->name) - 1);
                } else if (strcmp(key, "bootproto") == 0) {
                    if (strcmp(val, "static") == 0) {
                        cfg->use_dhcp = false;
                    } else {
                        cfg->use_dhcp = true;
                    }
                } else if (strcmp(key, "ipaddr") == 0) {
                    parse_ip(val, cfg->ip_addr);
                } else if (strcmp(key, "netmask") == 0) {
                    parse_ip(val, cfg->netmask);
                } else if (strcmp(key, "gateway") == 0) {
                    parse_ip(val, cfg->gateway);
                } else if (strcmp(key, "dns1") == 0) {
                    parse_ip(val, cfg->dns_primary);
                } else if (strcmp(key, "dns2") == 0) {
                    parse_ip(val, cfg->dns_secondary);
                }
            }
        }

        if (!next) break;
        line = next + 1;
    }

    if (version < 1) return -2; /* Invalid version or corrupted */
    return 0;
}

int net_config_save_atomic(const char* path, const net_config_t* cfg) {
    if (!path || !cfg) return -1;

    char tmp_path[128];
    strncpy(tmp_path, path, sizeof(tmp_path) - 5);
    strcat(tmp_path, ".tmp");

    sys_mkdir("/etc");
    sys_mkdir("/etc/elsea");

    int fd = sys_create(tmp_path, 0644);
    if (fd < 0) return -1;

    char out[512];
    char ip_str[20], mask_str[20], gw_str[20], d1_str[20], d2_str[20];
    struct in_addr in;

    memcpy(&in.s_addr, cfg->ip_addr, 4);
    strncpy(ip_str, inet_ntoa(in), sizeof(ip_str) - 1);
    memcpy(&in.s_addr, cfg->netmask, 4);
    strncpy(mask_str, inet_ntoa(in), sizeof(mask_str) - 1);
    memcpy(&in.s_addr, cfg->gateway, 4);
    strncpy(gw_str, inet_ntoa(in), sizeof(gw_str) - 1);
    memcpy(&in.s_addr, cfg->dns_primary, 4);
    strncpy(d1_str, inet_ntoa(in), sizeof(d1_str) - 1);
    memcpy(&in.s_addr, cfg->dns_secondary, 4);
    strncpy(d2_str, inet_ntoa(in), sizeof(d2_str) - 1);

    int pos = 0;
    const char* header = "# ELSEA OS Network Configuration\nversion=1\n";
    strcpy(out + pos, header);
    pos += (int)strlen(header);

    strcat(out + pos, "interface=");
    strcat(out + pos, cfg->name[0] ? cfg->name : "eth0");
    strcat(out + pos, "\n");
    pos = (int)strlen(out);

    if (cfg->use_dhcp) {
        strcat(out + pos, "bootproto=dhcp\n");
    } else {
        strcat(out + pos, "bootproto=static\n");
        pos = (int)strlen(out);
        strcat(out + pos, "ipaddr="); strcat(out + pos, ip_str); strcat(out + pos, "\n");
        pos = (int)strlen(out);
        strcat(out + pos, "netmask="); strcat(out + pos, mask_str); strcat(out + pos, "\n");
        pos = (int)strlen(out);
        strcat(out + pos, "gateway="); strcat(out + pos, gw_str); strcat(out + pos, "\n");
        pos = (int)strlen(out);
        strcat(out + pos, "dns1="); strcat(out + pos, d1_str); strcat(out + pos, "\n");
        pos = (int)strlen(out);
        strcat(out + pos, "dns2="); strcat(out + pos, d2_str); strcat(out + pos, "\n");
    }

    sys_write(fd, out, strlen(out));
    sys_close(fd);

    /* Atomic overwrite of target path */
    int tfd = sys_create(path, 0644);
    if (tfd >= 0) {
        sys_write(tfd, out, strlen(out));
        sys_close(tfd);
    }
    sys_unlink(tmp_path);
    return 0;
}

int net_config_restore_or_recover(const char* path, net_config_t* cfg) {
    if (!path || !cfg) return -1;
    int res = net_config_load(path, cfg);
    if (res == 0) {
        return 0;
    }

    /* Fallback to safe DHCP defaults */
    memset(cfg, 0, sizeof(net_config_t));
    strncpy(cfg->name, "eth0", sizeof(cfg->name) - 1);
    cfg->use_dhcp = true;
    net_config_save_atomic(path, cfg);
    return 1;
}

/* ──────────────────────────────────────────────────────────────────────────
   DEVICE MANAGER SYSCALL WRAPPERS & STRING HELPERS
   ────────────────────────────────────────────────────────────────────────── */

int sys_dev_get_count(void) {
    return (int)syscall0(SYS_DEV_GET_COUNT);
}

int sys_dev_get_info(uint32_t dev_id, dev_info_user_t* out_info) {
    return (int)syscall2(SYS_DEV_GET_INFO, (uint64_t)dev_id, (uint64_t)out_info);
}

int sys_dev_get_resrc(uint32_t dev_id, uint32_t res_index, dev_res_user_t* out_res) {
    return (int)syscall3(SYS_DEV_GET_RESRC, (uint64_t)dev_id, (uint64_t)res_index, (uint64_t)out_res);
}

int sys_dev_control(uint32_t dev_id, uint32_t cmd) {
    return (int)syscall2(SYS_DEV_CONTROL, (uint64_t)dev_id, (uint64_t)cmd);
}

const char* dev_bus_name(uint32_t bus_type) {
    switch (bus_type) {
        case 0: return "ROOT";
        case 1: return "PLATFORM";
        case 2: return "PCI";
        case 3: return "PCIE";
        case 4: return "USB";
        case 5: return "ACPI";
        default: return "UNKNOWN";
    }
}

const char* dev_class_name(uint32_t dev_class) {
    switch (dev_class) {
        case 1: return "System";
        case 2: return "Processor";
        case 3: return "Bridge";
        case 4: return "Storage";
        case 5: return "Network";
        case 6: return "Display";
        case 7: return "Multimedia";
        case 8: return "Input";
        case 9: return "SerialBus";
        default: return "Other";
    }
}

const char* dev_state_name(uint32_t state) {
    switch (state) {
        case 1: return "DISCOVERED";
        case 2: return "IDENTIFIED";
        case 3: return "RESOURCES_ASSIGNED";
        case 4: return "DRIVER_MATCHED";
        case 5: return "INITIALIZING";
        case 6: return "ACTIVE";
        case 7: return "DEGRADED";
        case 8: return "FAILED";
        case 9: return "STOPPED";
        default: return "UNKNOWN";
    }
}

/* ──────────────────────────────────────────────────────────────────────────
   SPRINT 7 PHASE 2: POWER MANAGEMENT SYSCALL WRAPPERS
   ────────────────────────────────────────────────────────────────────────── */

int sys_power_shutdown(void) {
    return (int)syscall0(SYS_POWER_SHUTDOWN);
}

int sys_power_reboot(void) {
    return (int)syscall0(SYS_POWER_REBOOT);
}

int sys_power_get_caps(power_caps_user_t* caps) {
    return (int)syscall1(SYS_POWER_GET_CAPS, (uint64_t)caps);
}

int sys_power_status(power_status_user_t* status) {
    return (int)syscall1(SYS_POWER_STATUS, (uint64_t)status);
}



