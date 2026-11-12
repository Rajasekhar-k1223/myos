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

#include "../drivers/gfx64.h"
#include "../drivers/ps2_64.h"
#include "../input/input64.h"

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

void syscall64_init(void);
bool syscall64_validate_user_ptr(const void* ptr, size_t len);
void syscall64_handler(registers64_t* regs);

#endif /* ELSEA_X86_64_SYSCALL64_H */

