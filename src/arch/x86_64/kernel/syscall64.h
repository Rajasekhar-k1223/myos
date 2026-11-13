#ifndef ELSEA_X86_64_SYSCALL64_H
#define ELSEA_X86_64_SYSCALL64_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../interrupts/idt64.h"

/* Syscall numbers */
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

/* Sockets API Syscalls (Sprint 6 Phase 7) */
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

/* Power Management Syscalls (Sprint 7 Phase 2) */
#define SYS_POWER_SHUTDOWN  51
#define SYS_POWER_REBOOT    52
#define SYS_POWER_GET_CAPS  53
#define SYS_POWER_STATUS    54

#include "../drivers/gfx64.h"
#include "../drivers/ps2_64.h"
#include "../input/input64.h"
#include "../devmgr/devmgr64.h"
#include "../power/power64.h"

/* Stat structure shared with userspace */
typedef struct {
    uint32_t size;
    uint32_t flags;
    uint32_t inode;
} elsea_stat_t;

/* Dirent structure shared with userspace */
typedef struct {
    char name[128];
    uint32_t size;
    uint32_t type; /* 1=file, 2=dir */
} elsea_dirent_t;

/* Process info structure for SYS_PS */
typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;
    uint32_t cpu_ticks;
    char name[32];
} elsea_proc_info_t;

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

void syscall64_init(void);
bool syscall64_validate_user_ptr(const void* ptr, size_t len);
void syscall64_handler(registers64_t* regs);

#endif /* ELSEA_X86_64_SYSCALL64_H */

