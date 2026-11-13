#ifndef ELSEA_USER64_LIBELSEA64_H
#define ELSEA_USER64_LIBELSEA64_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define SYS_EXIT      1
#define SYS_WRITE     2
#define SYS_READ      3
#define SYS_OPEN      4
#define SYS_CLOSE     5
#define SYS_SEEK      6
#define SYS_STAT      7
#define SYS_READDIR   8
#define SYS_CREATE    9
#define SYS_UNLINK    10
#define SYS_MKDIR     11
#define SYS_GETPID    12
#define SYS_GETPPID   13
#define SYS_YIELD     14
#define SYS_SLEEP     15
#define SYS_WAIT      16
#define SYS_EXEC      17
#define SYS_UPTIME    18
#define SYS_CLEAR     19
#define SYS_PS        20
#define SYS_GFX_INFO  21
#define SYS_GFX_PRESENT 22
#define SYS_GET_EVENT 23

/* Sockets API Syscalls */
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

/* Network Manager Syscalls (Sprint 6 Phase 8) */
#define SYS_NET_INFO      39
#define SYS_NET_CONFIG    40
#define SYS_NET_PING      41
#define SYS_NET_DNS_LOOKUP 42
#define SYS_NET_CONNS     43
#define SYS_NET_DHCP_RENEW 44
#define SYS_SETUID        45
#define SYS_GETUID        46

/* Device Manager Syscalls (Sprint 7 Phase 1) */
#define SYS_DEV_GET_COUNT 47
#define SYS_DEV_GET_INFO  48
#define SYS_DEV_GET_RESRC 49
#define SYS_DEV_CONTROL   50

/* Sockets API Constants & Types */
#define AF_UNSPEC       0
#define AF_INET         2

#define SOCK_STREAM     1
#define SOCK_DGRAM      2

#define IPPROTO_IP      0
#define IPPROTO_ICMP    1
#define IPPROTO_TCP     6
#define IPPROTO_UDP     17

#define SOL_SOCKET      1

#define SO_DEBUG        1
#define SO_REUSEADDR    2
#define SO_TYPE         3
#define SO_ERROR        4
#define SO_DONTROUTE    5
#define SO_BROADCAST    6
#define SO_SNDBUF       7
#define SO_RCVBUF       8
#define SO_KEEPALIVE    9
#define SO_OOBINLINE    10
#define SO_RCVTIMEO     20
#define SO_SNDTIMEO     21

#define SHUT_RD         0
#define SHUT_WR         1
#define SHUT_RDWR       2

#define POLLIN          0x0001
#define POLLPRI         0x0002
#define POLLOUT         0x0004
#define POLLERR         0x0008
#define POLLHUP         0x0010
#define POLLNVAL        0x0020

#define INADDR_ANY              0x00000000
#define INADDR_LOOPBACK         0x7f000001
#define INADDR_BROADCAST        0xffffffff
#define INADDR_NONE             0xffffffff

typedef uint32_t socklen_t;
typedef unsigned long nfds_t;

struct sockaddr {
    uint16_t sa_family;
    char     sa_data[14];
};

struct in_addr {
    uint32_t s_addr;
};

struct sockaddr_in {
    uint16_t       sin_family;
    uint16_t       sin_port;
    struct in_addr sin_addr;
    char           sin_zero[8];
};

struct timeval {
    long tv_sec;
    long tv_usec;
};

struct pollfd {
    int   fd;
    short events;
    short revents;
};

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
    uint32_t format; /* 0 = ARGB8888 */
} gfx_info_t;

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    const void* buffer;
} gfx_present_t;

#define EVENT_TYPE_KEY_DOWN      1
#define EVENT_TYPE_KEY_UP        2
#define EVENT_TYPE_MOUSE_MOVE    3
#define EVENT_TYPE_MOUSE_BUTTON  4

typedef struct {
    uint32_t type;
    uint32_t code;
    int32_t  param1;
    int32_t  param2;
} input_event_t;

typedef struct {
    uint32_t size;
    uint32_t flags;
    uint32_t inode;
} stat_t;

typedef struct {
    char name[128];
    uint32_t size;
    uint32_t type; /* 1=file, 2=dir */
} dirent_t;

typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;
    uint32_t cpu_ticks;
    char name[32];
} proc_info_t;

/* Syscall wrappers */
void sys_exit(int code);
int64_t sys_write(int fd, const void* buf, size_t count);
int64_t sys_read(int fd, void* buf, size_t count);
int sys_open(const char* path, int flags);
int sys_close(int fd);
int64_t sys_seek(int fd, int64_t offset, int whence);
int sys_stat(const char* path, stat_t* st);
int sys_readdir(const char* path, int index, dirent_t* dent);
int sys_create(const char* path, uint32_t mode);
int sys_unlink(const char* path);
int sys_mkdir(const char* path);
uint32_t sys_getpid(void);
uint32_t sys_getppid(void);
void sys_yield(void);
void sys_sleep(uint32_t ms);
int sys_wait(int pid, int* status);
int sys_exec(const char* path);
uint64_t sys_uptime(void);
void sys_clear(void);
int sys_ps(proc_info_t* buf, int max_entries);
int sys_gfx_info(gfx_info_t* info);
int sys_gfx_present(const gfx_present_t* req);
int sys_get_event(input_event_t* ev);

/* Socket API syscall wrappers */
int sys_socket(int domain, int type, int protocol);
int sys_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
int sys_listen(int sockfd, int backlog);
int sys_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
int sys_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
long sys_send(int sockfd, const void *buf, size_t len, int flags);
long sys_recv(int sockfd, void *buf, size_t len, int flags);
long sys_sendto(int sockfd, const void *buf, size_t len, int flags,
                const struct sockaddr *dest_addr, socklen_t addrlen);
long sys_recvfrom(int sockfd, void *buf, size_t len, int flags,
                  struct sockaddr *src_addr, socklen_t *addrlen);
int sys_shutdown(int sockfd, int how);
int sys_getsockname(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
int sys_getpeername(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
int sys_getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen);
int sys_setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen);
int sys_poll(struct pollfd *fds, nfds_t nfds, int timeout);

/* Network Manager Structures (Sprint 6 Phase 8) */
typedef struct {
    char     name[16];
    char     driver[32];
    uint8_t  mac[6];
    bool     link_up;
    uint32_t speed_mbps;
    bool     full_duplex;
    bool     dhcp_enabled;
    uint32_t dhcp_state;
    uint8_t  ip_addr[4];
    uint8_t  netmask[4];
    uint8_t  gateway[4];
    uint8_t  dns_primary[4];
    uint8_t  dns_secondary[4];
    uint8_t  dhcp_server[4];
    uint32_t lease_sec;
    uint64_t tx_packets;
    uint64_t tx_bytes;
    uint64_t tx_errors;
    uint64_t tx_dropped;
    uint64_t rx_packets;
    uint64_t rx_bytes;
    uint64_t rx_errors;
    uint64_t rx_dropped;
} net_info_t;

typedef struct {
    char     name[16];
    bool     use_dhcp;
    uint8_t  ip_addr[4];
    uint8_t  netmask[4];
    uint8_t  gateway[4];
    uint8_t  dns_primary[4];
    uint8_t  dns_secondary[4];
} net_config_t;

typedef struct {
    uint8_t  target_ip[4];
    uint32_t count;
    uint32_t timeout_ms;
    uint32_t transmitted;
    uint32_t received;
    uint32_t loss_pct;
    uint32_t min_rtt_ms;
    uint32_t max_rtt_ms;
    uint32_t avg_rtt_ms;
} net_ping_req_t;

typedef struct {
    char     domain[128];
    uint8_t  dns_server[4];
    uint32_t timeout_ms;
    uint8_t  ip_out[4];
    int      rcode;
    uint32_t rtt_ms;
} net_dns_req_t;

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

/* Network Manager Syscall Wrappers */
int sys_net_get_info(const char* ifname, net_info_t* info);
int sys_net_set_config(const net_config_t* config);
int sys_net_ping(net_ping_req_t* req);
int sys_net_dns_lookup(net_dns_req_t* req);
int sys_net_get_conns(net_conn_info_t* conns, int max_conns);
int sys_net_dhcp_renew(const char* ifname);
int sys_setuid(uint32_t uid);
uint32_t sys_getuid(void);

/* Network Configuration File Helpers */
int net_config_load(const char* path, net_config_t* cfg);
int net_config_save_atomic(const char* path, const net_config_t* cfg);
int net_config_restore_or_recover(const char* path, net_config_t* cfg);

/* Device Manager Structures & APIs */
typedef struct {
    uint32_t device_id;
    uint32_t parent_id;
    char     name[48];
    char     description[64];
    uint32_t bus_type;
    uint32_t device_class;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint16_t vendor_id;
    uint16_t device_id_code;
    uint8_t  has_pci;
    uint8_t  pci_bus;
    uint8_t  pci_slot;
    uint8_t  pci_func;
    char     acpi_hid[16];
    uint32_t state;
    char     driver_name[32];
    uint32_t driver_bound;
    uint32_t resource_count;
    char     diagnostic_msg[64];
    uint32_t error_code;
} dev_info_user_t;

typedef struct {
    uint32_t resource_id;
    uint32_t owner_dev_id;
    uint32_t type;
    char     name[32];
    uint64_t base;
    uint64_t length;
    uint64_t virt_addr;
    uint32_t extra1;
    uint32_t extra2;
    uint32_t is_allocated;
} dev_res_user_t;

int sys_dev_get_count(void);
int sys_dev_get_info(uint32_t dev_id, dev_info_user_t* out_info);
int sys_dev_get_resrc(uint32_t dev_id, uint32_t res_index, dev_res_user_t* out_res);
int sys_dev_control(uint32_t dev_id, uint32_t cmd);

/* Power Management Syscalls (Sprint 7 Phase 2) */
#define SYS_POWER_SHUTDOWN  51
#define SYS_POWER_REBOOT    52
#define SYS_POWER_GET_CAPS  53
#define SYS_POWER_STATUS    54

/* Power Management Reset Methods */
#define POWER_RESET_METHOD_NONE         0
#define POWER_RESET_METHOD_ACPI_IO      1
#define POWER_RESET_METHOD_ACPI_MMIO    2
#define POWER_RESET_METHOD_PCI_CF9      3
#define POWER_RESET_METHOD_PS2_KBD      4
#define POWER_RESET_METHOD_TRIPLE_FAULT 5

/* Power Management States */
#define POWER_STATE_IDLE                0
#define POWER_STATE_SHUTTING_DOWN       1
#define POWER_STATE_REBOOTING           2
#define POWER_STATE_FAILED              3

/* Power Management Actions */
#define POWER_ACTION_NONE               0
#define POWER_ACTION_SHUTDOWN           1
#define POWER_ACTION_REBOOT             2

/* Power Capabilities Structure (ABI) */
typedef struct {
    uint32_t s5_supported;
    uint32_t reset_supported;
    uint32_t reset_method;
    uint16_t pm1a_port;
    uint16_t pm1b_port;
    uint8_t  slp_typ_a;
    uint8_t  slp_typ_b;
    uint32_t aml_s5_verified;
    uint32_t fadt_valid;
    uint32_t dsdt_valid;
    /* Hardening additions */
    uint32_t pm1a_gas_space;
    uint32_t pm1a_bit_width;
    uint32_t pm1b_present;
    uint32_t fadt_reset_supported;
    uint32_t pci_reset_available;
    uint32_t kbd_reset_available;
    uint32_t dma_quiesced;
    uint32_t storage_flush_ok;
} power_caps_user_t;

/* Power Status Structure (ABI) */
typedef struct {
    uint32_t current_state;
    uint32_t last_action;
    int32_t  last_error;
    uint64_t uptime_seconds;
    /* Hardening additions */
    uint32_t detach_failures;
    uint32_t storage_flush_errors;
    uint32_t selected_reset_method;
} power_status_user_t;

int sys_power_shutdown(void);
int sys_power_reboot(void);
int sys_power_get_caps(power_caps_user_t* caps);
int sys_power_status(power_status_user_t* status);

const char* dev_bus_name(uint32_t bus_type);
const char* dev_class_name(uint32_t dev_class);
const char* dev_state_name(uint32_t state);

/* Socket helper utilities */
uint16_t htons(uint16_t val);
uint16_t ntohs(uint16_t val);
uint32_t htonl(uint32_t val);
uint32_t ntohl(uint32_t val);
int inet_aton(const char *cp, struct in_addr *inp);
uint32_t inet_addr(const char *cp);
char *inet_ntoa(struct in_addr in);

/* Userspace libc helpers */
void print(const char* str);
void println(const char* str);
void printf(const char* format, ...);
size_t strlen(const char* s);
int strcmp(const char* s1, const char* s2);
int strncmp(const char* s1, const char* s2, size_t n);
char* strcpy(char* dest, const char* src);
char* strncpy(char* dest, const char* src, size_t n);
char* strcat(char* dest, const char* src);
char* strchr(const char* s, int c);
char* strrchr(const char* s, int c);
void* memset(void* dest, int val, size_t len);
void* memcpy(void* dest, const void* src, size_t len);
void* memmove(void* dest, const void* src, size_t len);
int memcmp(const void* s1, const void* s2, size_t n);

#endif /* ELSEA_USER64_LIBELSEA64_H */

