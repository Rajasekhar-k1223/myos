#include "syscall64.h"
#include "process64.h"
#include "scheduler64.h"
#include "elf64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "shared/vfs/vfs.h"
#include <string.h>

#define USER_SPACE_MIN 0x0000000000400000ULL
#define USER_SPACE_MAX 0x0000800000000000ULL

void syscall64_init(void) {
    serial64_printf("[SYSCALL64] Native x86-64 System Call subsystem initialized.\n");
}

bool syscall64_validate_user_ptr(const void* ptr, size_t len) {
    if (!ptr) return false;
    uint64_t addr = (uint64_t)ptr;
    if (addr < USER_SPACE_MIN) return false;
    if (addr >= USER_SPACE_MAX) return false;
    if (addr + len > USER_SPACE_MAX) return false;
    if (addr + len < addr) return false; /* Overflow check */
    return true;
}

static void resolve_path(const char* in_path, char* out_path, size_t out_len) {
    if (!in_path || !out_path || out_len == 0) return;
    if (in_path[0] == '/') {
        strncpy(out_path, in_path, out_len - 1);
        out_path[out_len - 1] = '\0';
    } else {
        process64_t* cur = process64_get_current();
        const char* cwd = (cur && cur->cwd[0]) ? cur->cwd : "/";
        size_t cwd_len = strlen(cwd);
        strncpy(out_path, cwd, out_len - 1);
        out_path[out_len - 1] = '\0';
        if (cwd_len > 0 && cwd[cwd_len - 1] != '/') {
            strncat(out_path, "/", out_len - strlen(out_path) - 1);
        }
        strncat(out_path, in_path, out_len - strlen(out_path) - 1);
    }
}

void syscall64_handler(registers64_t* regs) {
    if (!regs) return;

    process64_t* cur = process64_get_current();
    bool is_user_call = (regs->cs == 0x1B);
    uint64_t sys_num = regs->rax;

    switch (sys_num) {
        case SYS_EXIT: {
            int code = (int)regs->rdi;
            process64_exit(code);
            scheduler64_switch(regs);
            break;
        }

        case SYS_WRITE: {
            int fd = (int)regs->rdi;
            const void* buf = (const void*)regs->rsi;
            size_t count = (size_t)regs->rdx;

            if (is_user_call && !syscall64_validate_user_ptr(buf, count)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            if (fd == 1 || fd == 2) {
                const char* s = (const char*)buf;
                for (size_t i = 0; i < count; i++) {
                    serial64_putc(s[i]);
                    fbconsole64_putc(s[i]);
                }
                regs->rax = count;
            } else if (fd >= 3 && fd < MAX_FD_PER_PROCESS && cur && cur->fds[fd].used) {
                proc_fd_t* pfd = &cur->fds[fd];
                int written = vfs64_write(pfd->vfs_fd, buf, count);
                regs->rax = written;
            } else {
                regs->rax = (uint64_t)-1; /* -EBADF */
            }
            break;
        }

        case SYS_READ: {
            int fd = (int)regs->rdi;
            void* buf = (void*)regs->rsi;
            size_t count = (size_t)regs->rdx;

            if (is_user_call && !syscall64_validate_user_ptr(buf, count)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            if (fd >= 3 && fd < MAX_FD_PER_PROCESS && cur && cur->fds[fd].used) {
                proc_fd_t* pfd = &cur->fds[fd];
                int bytes_read = vfs64_read(pfd->vfs_fd, buf, count);
                regs->rax = bytes_read;
            } else {
                regs->rax = (uint64_t)-1; /* -EBADF */
            }
            break;
        }

        case SYS_OPEN: {
            const char* path = (const char*)regs->rdi;
            int flags = (int)regs->rsi;

            if (is_user_call && !syscall64_validate_user_ptr(path, 1)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));

            int kfd = vfs64_open(full_path, flags ? flags : VFS_RDWR);
            if (kfd < 0) {
                kfd = vfs64_open(full_path, VFS_RDONLY);
            }
            if (kfd < 0) {
                regs->rax = (uint64_t)-2; /* -ENOENT */
                break;
            }

            int free_fd = -1;
            if (cur) {
                for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
                    if (!cur->fds[i].used) {
                        free_fd = i;
                        break;
                    }
                }
            }

            if (free_fd != -1) {
                cur->fds[free_fd].used = true;
                cur->fds[free_fd].vfs_fd = kfd;
                cur->fds[free_fd].flags = (uint32_t)flags;
                regs->rax = free_fd;
            } else {
                vfs64_close(kfd);
                regs->rax = (uint64_t)-24; /* -EMFILE */
            }
            break;
        }

        case SYS_CLOSE: {
            int fd = (int)regs->rdi;
            if (fd >= 3 && fd < MAX_FD_PER_PROCESS && cur && cur->fds[fd].used) {
                vfs64_close(cur->fds[fd].vfs_fd);
                cur->fds[fd].used = false;
                cur->fds[fd].vfs_fd = -1;
                regs->rax = 0;
            } else {
                regs->rax = (uint64_t)-1; /* -EBADF */
            }
            break;
        }

        case SYS_SEEK: {
            regs->rax = 0;
            break;
        }

        case SYS_STAT: {
            const char* path = (const char*)regs->rdi;
            elsea_stat_t* st = (elsea_stat_t*)regs->rsi;

            if (is_user_call && (!syscall64_validate_user_ptr(path, 1) || !syscall64_validate_user_ptr(st, sizeof(elsea_stat_t)))) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));

            int kfd = vfs64_open(full_path, VFS_RDONLY);
            if (kfd < 0) {
                regs->rax = (uint64_t)-2;
                break;
            }

            st->size = 64; /* Found */
            st->flags = 1;
            st->inode = (uint32_t)kfd + 10;
            vfs64_close(kfd);
            regs->rax = 0;
            break;
        }

        case SYS_READDIR: {
            const char* path = (const char*)regs->rdi;
            int index = (int)regs->rsi;
            elsea_dirent_t* dent = (elsea_dirent_t*)regs->rdx;

            if (is_user_call && (!syscall64_validate_user_ptr(path, 1) || !syscall64_validate_user_ptr(dent, sizeof(elsea_dirent_t)))) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));

            char names[32][64];
            int num = vfs64_readdir(full_path, names, 32);
            if (num > 0 && index < num) {
                strncpy(dent->name, names[index], sizeof(dent->name) - 1);
                dent->name[sizeof(dent->name) - 1] = '\0';
                dent->size = 0;
                dent->type = 1;
                regs->rax = 0;
            } else {
                regs->rax = (uint64_t)-1; /* End of directory */
            }
            break;
        }

        case SYS_CREATE: {
            const char* path = (const char*)regs->rdi;

            if (is_user_call && !syscall64_validate_user_ptr(path, 1)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));
            vfs64_create_file(full_path, "", 0);

            int kfd = vfs64_open(full_path, VFS_RDWR);
            if (kfd < 0) {
                regs->rax = (uint64_t)-1;
                break;
            }

            int free_fd = -1;
            if (cur) {
                for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
                    if (!cur->fds[i].used) {
                        free_fd = i;
                        break;
                    }
                }
            }

            if (free_fd != -1) {
                cur->fds[free_fd].used = true;
                cur->fds[free_fd].vfs_fd = kfd;
                cur->fds[free_fd].flags = VFS_RDWR;
                regs->rax = free_fd;
            } else {
                vfs64_close(kfd);
                regs->rax = (uint64_t)-24;
            }
            break;
        }

        case SYS_UNLINK: {
            const char* path = (const char*)regs->rdi;

            if (is_user_call && !syscall64_validate_user_ptr(path, 1)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));
            regs->rax = (uint64_t)vfs64_unlink(full_path);
            break;
        }

        case SYS_MKDIR: {
            const char* path = (const char*)regs->rdi;

            if (is_user_call && !syscall64_validate_user_ptr(path, 1)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));
            regs->rax = (uint64_t)vfs64_mkdir(full_path);
            break;
        }

        case SYS_GETPID: {
            regs->rax = cur ? cur->pid : 0;
            break;
        }

        case SYS_GETPPID: {
            regs->rax = cur ? cur->ppid : 0;
            break;
        }

        case SYS_YIELD: {
            regs->rax = 0;
            scheduler64_yield(regs);
            break;
        }

        case SYS_SLEEP: {
            uint32_t ms = (uint32_t)regs->rdi;
            regs->rax = 0;
            scheduler64_sleep(regs, ms / 10);
            break;
        }

        case SYS_WAIT: {
            int pid = (int)regs->rdi;
            int* status = (int*)regs->rsi;

            if (is_user_call && status && !syscall64_validate_user_ptr(status, sizeof(int))) {
                regs->rax = (uint64_t)-14;
                break;
            }

            bool found_child = false;
            process64_t* dead_child = NULL;

            for (int i = 0; i < MAX_PROCESSES; i++) {
                process64_t* p = process64_get_by_index(i);
                if (p && p->ppid == cur->pid) {
                    if (pid == -1 || p->pid == (uint32_t)pid) {
                        found_child = true;
                        if (p->state == PROCESS_STATE_ZOMBIE || p->state == PROCESS_STATE_TERMINATED) {
                            dead_child = p;
                            break;
                        }
                    }
                }
            }

            if (dead_child) {
                if (status) *status = dead_child->exit_code;
                uint32_t cpid = dead_child->pid;
                process64_destroy(dead_child);
                regs->rax = cpid;
            } else if (found_child) {
                /* Children exist but still running: yield and retry later */
                regs->rax = (uint64_t)-11; /* -EAGAIN */
                scheduler64_yield(regs);
            } else {
                regs->rax = (uint64_t)-10; /* -ECHILD */
            }
            break;
        }

        case SYS_EXEC: {
            const char* path = (const char*)regs->rdi;

            if (is_user_call && !syscall64_validate_user_ptr(path, 1)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char full_path[256];
            resolve_path(path, full_path, sizeof(full_path));

            /* Extract file name for process name */
            const char* bname = full_path;
            for (const char* p = full_path; *p; p++) {
                if (*p == '/' && *(p+1)) bname = p + 1;
            }

            process64_t* new_proc = process64_create_user(bname, full_path, cur ? cur->pid : 0);
            if (new_proc) {
                regs->rax = new_proc->pid;
            } else {
                regs->rax = (uint64_t)-1;
            }
            break;
        }

        case SYS_UPTIME: {
            regs->rax = scheduler64_get_uptime_ms();
            break;
        }

        case SYS_CLEAR: {
            fbconsole64_clear(0x000F172A);
            regs->rax = 0;
            break;
        }

        case SYS_PS: {
            elsea_proc_info_t* buf = (elsea_proc_info_t*)regs->rdi;
            int max_entries = (int)regs->rsi;

            if (is_user_call && !syscall64_validate_user_ptr(buf, sizeof(elsea_proc_info_t) * max_entries)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            int count = 0;
            for (int i = 0; i < MAX_PROCESSES && count < max_entries; i++) {
                process64_t* p = process64_get_by_index(i);
                if (p && p->state != PROCESS_STATE_UNUSED) {
                    buf[count].pid = p->pid;
                    buf[count].ppid = p->ppid;
                    buf[count].state = (uint32_t)p->state;
                    buf[count].cpu_ticks = p->cpu_ticks;
                    strncpy(buf[count].name, p->name, sizeof(buf[count].name) - 1);
                    buf[count].name[sizeof(buf[count].name) - 1] = '\0';
                    count++;
                }
            }
            regs->rax = count;
            break;
        }

        default:
            serial64_printf("[SYSCALL64] Unknown Syscall %d from PID %d!\n", sys_num, cur ? cur->pid : 0);
            regs->rax = (uint64_t)-38; /* -ENOSYS */
            break;
    }
}
