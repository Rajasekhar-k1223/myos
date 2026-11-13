#ifndef ELSEA_X86_64_PROCESS64_H
#define ELSEA_X86_64_PROCESS64_H

#include <stdint.h>
#include <stdbool.h>
#include "../interrupts/idt64.h"
#include "shared/vfs/vfs.h"

#define MAX_PROCESSES 16
#define MAX_FD_PER_PROCESS 16
#define PROCESS_STACK_SIZE 16384 /* 16 KiB kernel stack */

typedef enum {
    PROCESS_STATE_UNUSED = 0,
    PROCESS_STATE_CREATED,
    PROCESS_STATE_READY,
    PROCESS_STATE_RUNNING,
    PROCESS_STATE_BLOCKED,
    PROCESS_STATE_TERMINATED,
    PROCESS_STATE_ZOMBIE
} process_state_t;

typedef struct {
    bool used;
    bool is_socket;
    int vfs_fd;
    int socket_id;
    uint32_t flags;
} proc_fd_t;

typedef struct process64 {
    uint32_t pid;
    uint32_t ppid;
    char name[32];
    process_state_t state;
    int exit_code;
    bool is_user;

    uint64_t cr3;                 /* PML4 physical address */
    uint64_t kernel_stack_base;   /* Allocated kernel stack */
    uint64_t kernel_stack_top;    /* rsp0 in TSS */
    uint64_t user_stack_top;      /* User space RSP */
    uint64_t entry_point;         /* RIP */

    registers64_t context;        /* Saved CPU context */

    uint32_t sleep_ticks;
    uint32_t cpu_ticks;

    char cwd[128];
    uint32_t uid;
    uint32_t gid;
    proc_fd_t fds[MAX_FD_PER_PROCESS];
} process64_t;

void process64_init(void);
int process64_setuid(uint32_t uid);
uint32_t process64_getuid(void);
process64_t* process64_create_user(const char* name, const char* vfs_path, uint32_t ppid);
process64_t* process64_create_user_from_mem(const char* name, const void* elf_data, size_t size, uint32_t ppid);
process64_t* process64_get(uint32_t pid);
process64_t* process64_get_current(void);
void process64_set_current(process64_t* proc);
void process64_exit(int code);
void process64_destroy(process64_t* proc);
int process64_count(void);
process64_t* process64_get_by_index(int index);

#endif /* ELSEA_X86_64_PROCESS64_H */
