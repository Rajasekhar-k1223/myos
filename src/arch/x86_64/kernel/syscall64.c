#include "syscall64.h"
#include "process64.h"
#include "scheduler64.h"
#include "elf64.h"
#include "../cpu/cpu64.h"
#include "../memory/vmm64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "shared/vfs/vfs.h"
#include "../net/socket64.h"
#include "../net/net_device.h"
#include "../net/netif64.h"
#include "../net/icmp64.h"
#include "../net/dns64.h"
#include "../net/dhcp64.h"
#include "../devmgr/devmgr64.h"
#include <string.h>

#define USER_SPACE_MIN 0x0000000000200000ULL
#define USER_SPACE_MAX 0x0000800000000000ULL

void syscall64_init(void) {
    serial64_printf("[SYSCALL64] Native x86-64 System Call subsystem initialized.\n");
}

bool syscall64_validate_user_ptr(const void* ptr, size_t len) {
    if (!ptr) return false;
    uint64_t addr = (uint64_t)ptr;
    if (addr < USER_SPACE_MIN || addr >= USER_SPACE_MAX) return false;
    if (addr + len > USER_SPACE_MAX || addr + len < addr) return false;
    return vmm64_check_user_access((uint64_t*)read_cr3(), addr, len, false);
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

static inline bool is_valid_user_ptr(const void* ptr, size_t len, bool is_user_call) {
    if (!ptr) return false;
    uintptr_t addr = (uintptr_t)ptr;
    if (is_user_call) {
        if (addr < 0x1000) return false;
        if (addr >= 0xFFFF800000000000ULL) return false;
        if (addr + len < addr || addr + len >= 0xFFFF800000000000ULL) return false;
    }
    return true;
}

static int get_validated_socket_id(const process64_t* cur, int fd) {
    if (fd < 3 || fd >= MAX_FD_PER_PROCESS || !cur || !cur->fds[fd].used || !cur->fds[fd].is_socket) {
        return -9; /* -EBADF */
    }
    int sock_id = cur->fds[fd].socket_id;
    socket64_t* s = socket64_get(sock_id);
    if (!s || !s->in_use) {
        return -9; /* -EBADF */
    }
    if (cur->pid != 0 && s->owner_pid != cur->pid) {
        return -13; /* -EACCES */
    }
    return sock_id;
}

void syscall64_handler(registers64_t* regs) {
    if (!regs) return;

    process64_t* cur = process64_get_current();
    bool is_user_call = (regs->cs == 0x1B || (regs->cs & 3) == 3);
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
            const void* u_buf = (const void*)regs->rsi;
            size_t count = (size_t)regs->rdx;

            if (count > 0x1000000) { /* 16 MiB max write */
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }

            if (is_user_call && !syscall64_validate_user_ptr(u_buf, count)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            if (fd == 1 || fd == 2) {
                char chunk[256];
                size_t remaining = count;
                const char* src = (const char*)u_buf;

                while (remaining > 0) {
                    size_t to_copy = (remaining < sizeof(chunk)) ? remaining : sizeof(chunk);
                    if (is_user_call) {
                        if (copy_from_user64(chunk, src, to_copy) != 0) {
                            regs->rax = (uint64_t)-14;
                            return;
                        }
                    } else {
                        memcpy(chunk, src, to_copy);
                    }
                    for (size_t i = 0; i < to_copy; i++) {
                        serial64_putc(chunk[i]);
                        fbconsole64_putc(chunk[i]);
                    }
                    src += to_copy;
                    remaining -= to_copy;
                }
                regs->rax = count;
            } else if (fd >= 3 && fd < MAX_FD_PER_PROCESS && cur && cur->fds[fd].used) {
                proc_fd_t* pfd = &cur->fds[fd];
                if (pfd->is_socket) {
                    char chunk[1024];
                    size_t remaining = count;
                    const char* src = (const char*)u_buf;
                    size_t total_written = 0;
                    while (remaining > 0) {
                        size_t to_copy = (remaining < sizeof(chunk)) ? remaining : sizeof(chunk);
                        if (is_user_call) {
                            if (copy_from_user64(chunk, src, to_copy) != 0) {
                                regs->rax = (uint64_t)-14;
                                return;
                            }
                        } else {
                            memcpy(chunk, src, to_copy);
                        }
                        int written = socket64_send(pfd->socket_id, chunk, to_copy, 0);
                        if (written < 0) {
                            if (total_written > 0) break;
                            regs->rax = (uint64_t)written;
                            return;
                        }
                        total_written += written;
                        src += written;
                        remaining -= written;
                        if ((size_t)written < to_copy) break;
                    }
                    regs->rax = total_written;
                    break;
                }
                char chunk[512];
                size_t remaining = count;
                const char* src = (const char*)u_buf;
                size_t total_written = 0;

                while (remaining > 0) {
                    size_t to_copy = (remaining < sizeof(chunk)) ? remaining : sizeof(chunk);
                    if (is_user_call) {
                        if (copy_from_user64(chunk, src, to_copy) != 0) {
                            regs->rax = (uint64_t)-14;
                            return;
                        }
                    } else {
                        memcpy(chunk, src, to_copy);
                    }
                    int written = vfs64_write(pfd->vfs_fd, chunk, to_copy);
                    if (written <= 0) break;
                    total_written += written;
                    src += written;
                    remaining -= written;
                    if ((size_t)written < to_copy) break;
                }
                regs->rax = total_written;
            } else {
                regs->rax = (uint64_t)-9; /* -EBADF */
            }
            break;
        }

        case SYS_READ: {
            int fd = (int)regs->rdi;
            void* u_buf = (void*)regs->rsi;
            size_t count = (size_t)regs->rdx;

            if (count > 0x1000000) {
                regs->rax = (uint64_t)-22;
                break;
            }

            if (is_user_call && !vmm64_check_user_access((uint64_t*)read_cr3(), (uint64_t)u_buf, count, true)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            if (fd >= 3 && fd < MAX_FD_PER_PROCESS && cur && cur->fds[fd].used) {
                proc_fd_t* pfd = &cur->fds[fd];
                if (pfd->is_socket) {
                    char chunk[1024];
                    size_t to_read = (count < sizeof(chunk)) ? count : sizeof(chunk);
                    int bytes = socket64_recv(pfd->socket_id, chunk, to_read, 0);
                    if (bytes < 0) {
                        regs->rax = (uint64_t)bytes;
                        break;
                    }
                    if (bytes > 0) {
                        if (is_user_call) {
                            if (copy_to_user64(u_buf, chunk, bytes) != 0) {
                                regs->rax = (uint64_t)-14;
                                return;
                            }
                        } else {
                            memcpy(u_buf, chunk, bytes);
                        }
                    }
                    regs->rax = bytes;
                    break;
                }
                char chunk[512];
                size_t remaining = count;
                char* dst = (char*)u_buf;
                size_t total_read = 0;

                while (remaining > 0) {
                    size_t to_read = (remaining < sizeof(chunk)) ? remaining : sizeof(chunk);
                    int bytes = vfs64_read(pfd->vfs_fd, chunk, to_read);
                    if (bytes <= 0) break;

                    if (is_user_call) {
                        if (copy_to_user64(dst, chunk, bytes) != 0) {
                            regs->rax = (uint64_t)-14;
                            return;
                        }
                    } else {
                        memcpy(dst, chunk, bytes);
                    }
                    total_read += bytes;
                    dst += bytes;
                    remaining -= bytes;
                    if ((size_t)bytes < to_read) break;
                }
                regs->rax = total_read;
            } else {
                regs->rax = (uint64_t)-9; /* -EBADF */
            }
            break;
        }

        case SYS_OPEN: {
            const char* u_path = (const char*)regs->rdi;
            int flags = (int)regs->rsi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            if (kpath[0] == '\0') {
                regs->rax = (uint64_t)-2; /* -ENOENT */
                break;
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));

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
                if (cur->fds[fd].is_socket) {
                    socket64_close(cur->fds[fd].socket_id);
                    cur->fds[fd].used = false;
                    cur->fds[fd].is_socket = false;
                    cur->fds[fd].socket_id = -1;
                    regs->rax = 0;
                } else {
                    vfs64_close(cur->fds[fd].vfs_fd);
                    cur->fds[fd].used = false;
                    cur->fds[fd].vfs_fd = -1;
                    regs->rax = 0;
                }
            } else {
                regs->rax = (uint64_t)-9; /* -EBADF */
            }
            break;
        }

        case SYS_SEEK: {
            regs->rax = 0;
            break;
        }

        case SYS_STAT: {
            const char* u_path = (const char*)regs->rdi;
            elsea_stat_t* u_st = (elsea_stat_t*)regs->rsi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));

            int kfd = vfs64_open(full_path, VFS_RDONLY);
            if (kfd < 0) {
                regs->rax = (uint64_t)-2;
                break;
            }

            elsea_stat_t kst;
            kst.size = 64;
            kst.flags = 1;
            kst.inode = (uint32_t)kfd + 10;
            vfs64_close(kfd);

            if (is_user_call) {
                if (copy_to_user64(u_st, &kst, sizeof(kst)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_st, &kst, sizeof(kst));
            }
            regs->rax = 0;
            break;
        }

        case SYS_READDIR: {
            const char* u_path = (const char*)regs->rdi;
            int index = (int)regs->rsi;
            elsea_dirent_t* u_dent = (elsea_dirent_t*)regs->rdx;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));

            char names[32][64];
            int num = vfs64_readdir(full_path, names, 32);
            if (num > 0 && index < num) {
                elsea_dirent_t kdent;
                strncpy(kdent.name, names[index], sizeof(kdent.name) - 1);
                kdent.name[sizeof(kdent.name) - 1] = '\0';
                kdent.size = 0;
                kdent.type = 1;

                if (is_user_call) {
                    if (copy_to_user64(u_dent, &kdent, sizeof(kdent)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_dent, &kdent, sizeof(kdent));
                }
                regs->rax = 0;
            } else {
                regs->rax = (uint64_t)-1;
            }
            break;
        }

        case SYS_CREATE: {
            const char* u_path = (const char*)regs->rdi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));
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
            const char* u_path = (const char*)regs->rdi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));
            regs->rax = (uint64_t)vfs64_unlink(full_path);
            break;
        }

        case SYS_MKDIR: {
            const char* u_path = (const char*)regs->rdi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));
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
            int* u_status = (int*)regs->rsi;

            if (is_user_call && u_status && !vmm64_check_user_access((uint64_t*)read_cr3(), (uint64_t)u_status, sizeof(int), true)) {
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
                int kstatus = dead_child->exit_code;
                if (u_status) {
                    if (is_user_call) {
                        copy_to_user64(u_status, &kstatus, sizeof(int));
                    } else {
                        *u_status = kstatus;
                    }
                }
                uint32_t cpid = dead_child->pid;
                process64_destroy(dead_child);
                regs->rax = cpid;
            } else if (found_child) {
                regs->rax = (uint64_t)-11; /* -EAGAIN */
                scheduler64_yield(regs);
            } else {
                regs->rax = (uint64_t)-10; /* -ECHILD */
            }
            break;
        }

        case SYS_EXEC: {
            const char* u_path = (const char*)regs->rdi;

            char kpath[256];
            if (is_user_call) {
                if (copy_user_string64(kpath, u_path, sizeof(kpath)) < 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                strncpy(kpath, u_path, sizeof(kpath) - 1);
                kpath[sizeof(kpath) - 1] = '\0';
            }

            char full_path[256];
            resolve_path(kpath, full_path, sizeof(full_path));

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
            elsea_proc_info_t* u_buf = (elsea_proc_info_t*)regs->rdi;
            int max_entries = (int)regs->rsi;

            if (max_entries <= 0 || max_entries > MAX_PROCESSES) {
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }

            if (is_user_call && !vmm64_check_user_access((uint64_t*)read_cr3(), (uint64_t)u_buf, sizeof(elsea_proc_info_t) * max_entries, true)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            elsea_proc_info_t kinfo[16];
            int count = 0;
            for (int i = 0; i < MAX_PROCESSES && count < max_entries; i++) {
                process64_t* p = process64_get_by_index(i);
                if (p && p->state != PROCESS_STATE_UNUSED) {
                    kinfo[count].pid = p->pid;
                    kinfo[count].ppid = p->ppid;
                    kinfo[count].state = (uint32_t)p->state;
                    kinfo[count].cpu_ticks = p->cpu_ticks;
                    strncpy(kinfo[count].name, p->name, sizeof(kinfo[count].name) - 1);
                    kinfo[count].name[sizeof(kinfo[count].name) - 1] = '\0';
                    count++;
                }
            }

            if (is_user_call) {
                if (copy_to_user64(u_buf, kinfo, count * sizeof(elsea_proc_info_t)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_buf, kinfo, count * sizeof(elsea_proc_info_t));
            }
            regs->rax = count;
            break;
        }

        case SYS_GFX_INFO: {
            elsea_gfx_info_t* u_info = (elsea_gfx_info_t*)regs->rdi;
            elsea_gfx_info_t kinfo;
            gfx64_get_info(&kinfo);

            if (is_user_call) {
                if (copy_to_user64(u_info, &kinfo, sizeof(kinfo)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_info, &kinfo, sizeof(kinfo));
            }
            regs->rax = 0;
            break;
        }

        case SYS_GFX_PRESENT: {
            const elsea_gfx_present_t* u_req = (const elsea_gfx_present_t*)regs->rdi;
            elsea_gfx_present_t kreq;

            if (is_user_call) {
                if (copy_from_user64(&kreq, u_req, sizeof(kreq)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(&kreq, u_req, sizeof(kreq));
            }

            int ret = gfx64_present(&kreq, is_user_call);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_GET_EVENT: {
            elsea_input_event_t* u_ev = (elsea_input_event_t*)regs->rdi;
            if (is_user_call) {
                if (!u_ev || !vmm64_check_user_access((uint64_t*)read_cr3(), (uint64_t)u_ev, sizeof(elsea_input_event_t), true)) {
                    regs->rax = (uint64_t)-14; /* -EFAULT */
                    break;
                }
            } else if (!u_ev) {
                regs->rax = (uint64_t)-14;
                break;
            }

            elsea_input_event_t kev;
            bool got = input64_pop_legacy(&kev);
            if (!got) {
                got = ps2_64_pop_event(&kev);
            }
            if (!got) {
                regs->rax = 0;
                break;
            }

            if (is_user_call) {
                if (copy_to_user64(u_ev, &kev, sizeof(kev)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_ev, &kev, sizeof(kev));
            }
            regs->rax = 1;
            break;
        }

        /* -----------------------------------------------------------------
         * Sprint 6 Phase 7: Sockets API Syscalls
         * ----------------------------------------------------------------- */
        case SYS_SOCKET: {
            int domain = (int)regs->rdi;
            int type = (int)regs->rsi;
            int protocol = (int)regs->rdx;

            int free_fd = -1;
            if (cur) {
                for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
                    if (!cur->fds[i].used) {
                        free_fd = i;
                        break;
                    }
                }
            }
            if (free_fd == -1) {
                regs->rax = (uint64_t)-24; /* -EMFILE */
                break;
            }

            int s_id = socket64_create(domain, type, protocol);
            if (s_id < 0) {
                regs->rax = (uint64_t)s_id;
                break;
            }

            cur->fds[free_fd].used = true;
            cur->fds[free_fd].is_socket = true;
            cur->fds[free_fd].socket_id = s_id;
            cur->fds[free_fd].flags = 0;
            regs->rax = free_fd;
            break;
        }

        case SYS_BIND: {
            int fd = (int)regs->rdi;
            const struct sockaddr* u_addr = (const struct sockaddr*)regs->rsi;
            socklen_t addrlen = (socklen_t)regs->rdx;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_addr, sizeof(struct sockaddr_in), is_user_call)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }
            if (addrlen < sizeof(struct sockaddr_in) || addrlen > 128) {
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }
            struct sockaddr_in kaddr;
            if (is_user_call) {
                if (copy_from_user64(&kaddr, u_addr, sizeof(struct sockaddr_in)) != 0) {
                    regs->rax = (uint64_t)-14; /* -EFAULT */
                    break;
                }
            } else {
                memcpy(&kaddr, u_addr, sizeof(struct sockaddr_in));
            }

            int ret = socket64_bind(sock_id, (struct sockaddr*)&kaddr, addrlen);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_LISTEN: {
            int fd = (int)regs->rdi;
            int backlog = (int)regs->rsi;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            int ret = socket64_listen(sock_id, backlog);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_ACCEPT: {
            int fd = (int)regs->rdi;
            struct sockaddr* u_addr = (struct sockaddr*)regs->rsi;
            socklen_t* u_addrlen = (socklen_t*)regs->rdx;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (u_addr && !is_valid_user_ptr(u_addr, sizeof(struct sockaddr_in), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }
            if (u_addrlen && !is_valid_user_ptr(u_addrlen, sizeof(socklen_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            int free_fd = -1;
            for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
                if (!cur->fds[i].used) {
                    free_fd = i;
                    break;
                }
            }
            if (free_fd == -1) {
                regs->rax = (uint64_t)-24; /* -EMFILE */
                break;
            }

            struct sockaddr_in kaddr;
            socklen_t kaddrlen = sizeof(kaddr);

            int new_sock = socket64_accept(sock_id, (struct sockaddr*)&kaddr, &kaddrlen);
            if (new_sock < 0) {
                regs->rax = (uint64_t)new_sock;
                break;
            }

            if (u_addr && u_addrlen) {
                if (is_user_call) {
                    socklen_t u_len = 0;
                    if (copy_from_user64(&u_len, u_addrlen, sizeof(socklen_t)) != 0) {
                        socket64_close(new_sock);
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                    size_t to_copy = (u_len < kaddrlen) ? u_len : kaddrlen;
                    if (copy_to_user64(u_addr, &kaddr, to_copy) != 0 ||
                        copy_to_user64(u_addrlen, &kaddrlen, sizeof(socklen_t)) != 0) {
                        socket64_close(new_sock);
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    size_t to_copy = (*u_addrlen < kaddrlen) ? *u_addrlen : kaddrlen;
                    memcpy(u_addr, &kaddr, to_copy);
                    *u_addrlen = kaddrlen;
                }
            }

            cur->fds[free_fd].used = true;
            cur->fds[free_fd].is_socket = true;
            cur->fds[free_fd].socket_id = new_sock;
            cur->fds[free_fd].flags = 0;
            regs->rax = free_fd;
            break;
        }

        case SYS_CONNECT: {
            int fd = (int)regs->rdi;
            const struct sockaddr* u_addr = (const struct sockaddr*)regs->rsi;
            socklen_t addrlen = (socklen_t)regs->rdx;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_addr, sizeof(struct sockaddr_in), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }
            if (addrlen < sizeof(struct sockaddr_in) || addrlen > 128) {
                regs->rax = (uint64_t)-22;
                break;
            }

            struct sockaddr_in kaddr;
            if (is_user_call) {
                if (copy_from_user64(&kaddr, u_addr, sizeof(struct sockaddr_in)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(&kaddr, u_addr, sizeof(struct sockaddr_in));
            }

            int ret = socket64_connect(sock_id, (const struct sockaddr*)&kaddr, addrlen);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_SEND: {
            int fd = (int)regs->rdi;
            const void* u_buf = (const void*)regs->rsi;
            size_t count = (size_t)regs->rdx;
            int flags = (int)regs->r10;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if ((int64_t)count < 0 || count > 0x1000000) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (count > 0 && !is_valid_user_ptr(u_buf, count, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char chunk[1024];
            size_t remaining = count;
            const char* src = (const char*)u_buf;
            size_t total_written = 0;
            while (remaining > 0) {
                size_t to_copy = (remaining < sizeof(chunk)) ? remaining : sizeof(chunk);
                if (is_user_call) {
                    if (copy_from_user64(chunk, src, to_copy) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(chunk, src, to_copy);
                }
                int written = socket64_send(sock_id, chunk, to_copy, flags);
                if (written < 0) {
                    if (total_written > 0) break;
                    regs->rax = (uint64_t)written;
                    break;
                }
                total_written += written;
                src += written;
                remaining -= written;
                if ((size_t)written < to_copy) break;
            }
            regs->rax = total_written;
            break;
        }

        case SYS_RECV: {
            int fd = (int)regs->rdi;
            void* u_buf = (void*)regs->rsi;
            size_t count = (size_t)regs->rdx;
            int flags = (int)regs->r10;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if ((int64_t)count < 0 || count > 0x1000000) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (count > 0 && !is_valid_user_ptr(u_buf, count, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char chunk[1024];
            size_t to_read = (count < sizeof(chunk)) ? count : sizeof(chunk);
            int bytes = socket64_recv(sock_id, chunk, to_read, flags);
            if (bytes < 0) {
                regs->rax = (uint64_t)bytes;
                break;
            }
            if (bytes > 0) {
                if (is_user_call) {
                    if (copy_to_user64(u_buf, chunk, bytes) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_buf, chunk, bytes);
                }
            }
            regs->rax = bytes;
            break;
        }

        case SYS_SENDTO: {
            int fd = (int)regs->rdi;
            const void* u_buf = (const void*)regs->rsi;
            size_t count = (size_t)regs->rdx;
            int flags = (int)regs->r10;
            const struct sockaddr* u_dest = (const struct sockaddr*)regs->r8;
            socklen_t addrlen = (socklen_t)regs->r9;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if ((int64_t)count < 0 || count > 65536) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (count > 0 && !is_valid_user_ptr(u_buf, count, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            struct sockaddr_in kdest;
            const struct sockaddr* pdest = NULL;
            if (u_dest) {
                if (addrlen < sizeof(struct sockaddr_in)) {
                    regs->rax = (uint64_t)-22;
                    break;
                }
                if (!is_valid_user_ptr(u_dest, sizeof(struct sockaddr_in), is_user_call)) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
                if (is_user_call) {
                    if (copy_from_user64(&kdest, u_dest, sizeof(struct sockaddr_in)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(&kdest, u_dest, sizeof(struct sockaddr_in));
                }
                pdest = (const struct sockaddr*)&kdest;
            }

            char kbuf[1500];
            if (count > sizeof(kbuf)) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (is_user_call) {
                if (copy_from_user64(kbuf, u_buf, count) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(kbuf, u_buf, count);
            }

            int ret = socket64_sendto(sock_id, kbuf, count, flags, pdest, addrlen);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_RECVFROM: {
            int fd = (int)regs->rdi;
            void* u_buf = (void*)regs->rsi;
            size_t count = (size_t)regs->rdx;
            int flags = (int)regs->r10;
            struct sockaddr* u_src = (struct sockaddr*)regs->r8;
            socklen_t* u_addrlen = (socklen_t*)regs->r9;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if ((int64_t)count < 0 || count > 65536) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (count > 0 && !is_valid_user_ptr(u_buf, count, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }
            if (u_src && !is_valid_user_ptr(u_src, sizeof(struct sockaddr_in), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }
            if (u_addrlen && !is_valid_user_ptr(u_addrlen, sizeof(socklen_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char kbuf[1500];
            size_t to_read = (count < sizeof(kbuf)) ? count : sizeof(kbuf);
            struct sockaddr_in ksrc;
            socklen_t ksrc_len = sizeof(ksrc);

            int bytes = socket64_recvfrom(sock_id, kbuf, to_read, flags,
                                          u_src ? (struct sockaddr*)&ksrc : NULL,
                                          u_src ? &ksrc_len : NULL);
            if (bytes < 0) {
                regs->rax = (uint64_t)bytes;
                break;
            }

            if (bytes > 0) {
                if (is_user_call) {
                    if (copy_to_user64(u_buf, kbuf, bytes) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_buf, kbuf, bytes);
                }
            }

            if (u_src && u_addrlen) {
                if (is_user_call) {
                    socklen_t user_len = 0;
                    if (copy_from_user64(&user_len, u_addrlen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                    size_t cplen = (user_len < ksrc_len) ? user_len : ksrc_len;
                    if (copy_to_user64(u_src, &ksrc, cplen) != 0 ||
                        copy_to_user64(u_addrlen, &ksrc_len, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    size_t cplen = (*u_addrlen < ksrc_len) ? *u_addrlen : ksrc_len;
                    memcpy(u_src, &ksrc, cplen);
                    *u_addrlen = ksrc_len;
                }
            }

            regs->rax = bytes;
            break;
        }

        case SYS_SHUTDOWN: {
            int fd = (int)regs->rdi;
            int how = (int)regs->rsi;
            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            int ret = socket64_shutdown(sock_id, how);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_GETSOCKNAME: {
            int fd = (int)regs->rdi;
            struct sockaddr* u_addr = (struct sockaddr*)regs->rsi;
            socklen_t* u_addrlen = (socklen_t*)regs->rdx;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_addr, sizeof(struct sockaddr_in), is_user_call) ||
                !is_valid_user_ptr(u_addrlen, sizeof(socklen_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            struct sockaddr_in kaddr;
            socklen_t klen = sizeof(kaddr);
            int ret = socket64_getsockname(sock_id, (struct sockaddr*)&kaddr, &klen);
            if (ret == 0) {
                if (is_user_call) {
                    socklen_t ulen = 0;
                    if (copy_from_user64(&ulen, u_addrlen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                    size_t cplen = (ulen < klen) ? ulen : klen;
                    if (copy_to_user64(u_addr, &kaddr, cplen) != 0 ||
                        copy_to_user64(u_addrlen, &klen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    size_t cplen = (*u_addrlen < klen) ? *u_addrlen : klen;
                    memcpy(u_addr, &kaddr, cplen);
                    *u_addrlen = klen;
                }
            }
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_GETPEERNAME: {
            int fd = (int)regs->rdi;
            struct sockaddr* u_addr = (struct sockaddr*)regs->rsi;
            socklen_t* u_addrlen = (socklen_t*)regs->rdx;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_addr, sizeof(struct sockaddr_in), is_user_call) ||
                !is_valid_user_ptr(u_addrlen, sizeof(socklen_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            struct sockaddr_in kaddr;
            socklen_t klen = sizeof(kaddr);
            int ret = socket64_getpeername(sock_id, (struct sockaddr*)&kaddr, &klen);
            if (ret == 0) {
                if (is_user_call) {
                    socklen_t ulen = 0;
                    if (copy_from_user64(&ulen, u_addrlen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                    size_t cplen = (ulen < klen) ? ulen : klen;
                    if (copy_to_user64(u_addr, &kaddr, cplen) != 0 ||
                        copy_to_user64(u_addrlen, &klen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    size_t cplen = (*u_addrlen < klen) ? *u_addrlen : klen;
                    memcpy(u_addr, &kaddr, cplen);
                    *u_addrlen = klen;
                }
            }
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_GETSOCKOPT: {
            int fd = (int)regs->rdi;
            int level = (int)regs->rsi;
            int optname = (int)regs->rdx;
            void* u_optval = (void*)regs->r10;
            socklen_t* u_optlen = (socklen_t*)regs->r8;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_optval, sizeof(int), is_user_call) ||
                !is_valid_user_ptr(u_optlen, sizeof(socklen_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            uint8_t kopt[64];
            socklen_t klen = sizeof(kopt);
            if (is_user_call) {
                if (copy_from_user64(&klen, u_optlen, sizeof(socklen_t)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
                if (klen > sizeof(kopt)) klen = sizeof(kopt);
            } else {
                if (*u_optlen < klen) klen = *u_optlen;
            }

            int ret = socket64_getsockopt(sock_id, level, optname, kopt, &klen);
            if (ret == 0) {
                if (is_user_call) {
                    if (copy_to_user64(u_optval, kopt, klen) != 0 ||
                        copy_to_user64(u_optlen, &klen, sizeof(socklen_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_optval, kopt, klen);
                    *u_optlen = klen;
                }
            }
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_SETSOCKOPT: {
            int fd = (int)regs->rdi;
            int level = (int)regs->rsi;
            int optname = (int)regs->rdx;
            const void* u_optval = (const void*)regs->r10;
            socklen_t optlen = (socklen_t)regs->r8;

            int sock_id = get_validated_socket_id(cur, fd);
            if (sock_id < 0) {
                regs->rax = (uint64_t)sock_id;
                break;
            }
            if (!is_valid_user_ptr(u_optval, optlen, is_user_call) || optlen > 64) {
                regs->rax = (uint64_t)-22;
                break;
            }

            uint8_t kopt[64];
            if (is_user_call) {
                if (copy_from_user64(kopt, u_optval, optlen) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(kopt, u_optval, optlen);
            }

            int ret = socket64_setsockopt(sock_id, level, optname, kopt, optlen);
            regs->rax = (uint64_t)ret;
            break;
        }

        case SYS_POLL: {
            struct pollfd* u_fds = (struct pollfd*)regs->rdi;
            nfds_t nfds = (nfds_t)regs->rsi;
            int timeout_ms = (int)regs->rdx;

            if (nfds > 16) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (!u_fds && nfds > 0) {
                regs->rax = (uint64_t)-14;
                break;
            }

            struct pollfd kfds[16];
            if (nfds > 0) {
                if (is_user_call) {
                    if (copy_from_user64(kfds, u_fds, nfds * sizeof(struct pollfd)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(kfds, u_fds, nfds * sizeof(struct pollfd));
                }
            }

            uint64_t start_tick = scheduler64_get_ticks();
            uint32_t poll_loops = 0;
            int ready = 0;
            net_device_t* dev = net_device_get_default();

            while (1) {
                if (dev && dev->ops.poll_rx) dev->ops.poll_rx(dev);
                ready = 0;

                for (nfds_t i = 0; i < nfds; i++) {
                    kfds[i].revents = 0;
                    int fd = kfds[i].fd;
                    if (fd < 3 || fd >= MAX_FD_PER_PROCESS || !cur || !cur->fds[fd].used) {
                        kfds[i].revents = POLLNVAL;
                        ready++;
                        continue;
                    }
                    if (!cur->fds[fd].is_socket) {
                        /* Regular VFS file: treat as ready for RW */
                        if (kfds[i].events & POLLIN) kfds[i].revents |= POLLIN;
                        if (kfds[i].events & POLLOUT) kfds[i].revents |= POLLOUT;
                        if (kfds[i].revents) ready++;
                        continue;
                    }

                    int sock_id = get_validated_socket_id(cur, fd);
                    if (sock_id < 0) {
                        kfds[i].revents = POLLNVAL;
                        ready++;
                        continue;
                    }
                    short rev = 0;
                    socket64_poll(sock_id, kfds[i].events, &rev);
                    kfds[i].revents = rev;
                    if (rev != 0) ready++;
                }

                if (ready > 0) break;
                if (timeout_ms == 0) break;
                if (timeout_ms > 0) {
                    uint64_t elapsed_ms = (scheduler64_get_ticks() - start_tick) * 10;
                    if ((int)elapsed_ms >= timeout_ms || ++poll_loops > (uint32_t)timeout_ms * 500) break;
                }
                io_wait();
            }

            if (nfds > 0) {
                if (is_user_call) {
                    if (copy_to_user64(u_fds, kfds, nfds * sizeof(struct pollfd)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_fds, kfds, nfds * sizeof(struct pollfd));
                }
            }

            regs->rax = ready;
            break;
        }

        case SYS_NET_INFO: {
            const char* u_ifname = (const char*)regs->rdi;
            net_info_t* u_info = (net_info_t*)regs->rsi;

            if (!u_info) {
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }
            if (!is_valid_user_ptr(u_info, sizeof(net_info_t), is_user_call)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }
            if (u_ifname && !is_valid_user_ptr(u_ifname, 1, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char kifname[16] = {0};
            if (u_ifname) {
                if (is_user_call) {
                    if (copy_from_user64(kifname, u_ifname, sizeof(kifname) - 1) != 0) {
                        regs->rax = (uint64_t)-14; /* -EFAULT */
                        break;
                    }
                } else {
                    strncpy(kifname, u_ifname, sizeof(kifname) - 1);
                }
            }

            netif_t* nif = (kifname[0] != '\0') ? netif_get_by_name(kifname) : netif_get_default();
            if (!nif) {
                regs->rax = (uint64_t)-19; /* -ENODEV */
                break;
            }

            net_info_t kinfo;
            memset(&kinfo, 0, sizeof(kinfo));
            strncpy(kinfo.name, nif->name, sizeof(kinfo.name) - 1);
            if (nif->device) {
                strncpy(kinfo.driver, nif->device->driver_name[0] ? nif->device->driver_name : "Unknown", sizeof(kinfo.driver) - 1);
                memcpy(kinfo.mac, nif->device->mac_addr, 6);
                kinfo.link_up = nif->device->link_up && nif->is_up;
                kinfo.speed_mbps = nif->device->speed_mbps;
                kinfo.full_duplex = nif->device->full_duplex;
                kinfo.tx_packets = nif->device->tx_packets;
                kinfo.tx_bytes = nif->device->tx_bytes;
                kinfo.tx_errors = nif->device->tx_errors;
                kinfo.tx_dropped = nif->device->tx_dropped;
                kinfo.rx_packets = nif->device->rx_packets;
                kinfo.rx_bytes = nif->device->rx_bytes;
                kinfo.rx_errors = nif->device->rx_errors;
                kinfo.rx_dropped = nif->device->rx_dropped;
            } else {
                strncpy(kinfo.driver, "Unknown", sizeof(kinfo.driver) - 1);
                kinfo.link_up = nif->is_up;
            }

            kinfo.dhcp_enabled = nif->dhcp_enabled;
            kinfo.dhcp_state = (uint32_t)nif->dhcp_state;
            memcpy(kinfo.ip_addr, nif->ip_addr, 4);
            memcpy(kinfo.netmask, nif->netmask, 4);
            memcpy(kinfo.gateway, nif->gateway, 4);
            memcpy(kinfo.dns_primary, nif->dns_servers[0], 4);
            memcpy(kinfo.dns_secondary, nif->dns_servers[1], 4);
            memcpy(kinfo.dhcp_server, nif->dhcp_server, 4);
            kinfo.lease_sec = nif->lease_duration_sec;

            if (is_user_call) {
                if (copy_to_user64(u_info, &kinfo, sizeof(kinfo)) != 0) {
                    regs->rax = (uint64_t)-14; /* -EFAULT */
                    break;
                }
            } else {
                memcpy(u_info, &kinfo, sizeof(kinfo));
            }

            regs->rax = 0;
            break;
        }

        case SYS_NET_CONFIG: {
            const net_config_t* u_cfg = (const net_config_t*)regs->rdi;
            if (!u_cfg) {
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }

            /* Authorization check: UID must be 0 (root/administrator) */
            if (cur && cur->uid != 0) {
                regs->rax = (uint64_t)-1; /* -EPERM */
                break;
            }
            if (!is_valid_user_ptr(u_cfg, sizeof(net_config_t), is_user_call)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            net_config_t kcfg;
            if (is_user_call) {
                if (copy_from_user64(&kcfg, u_cfg, sizeof(kcfg)) != 0) {
                    regs->rax = (uint64_t)-14; /* -EFAULT */
                    break;
                }
            } else {
                memcpy(&kcfg, u_cfg, sizeof(kcfg));
            }

            netif_t* nif = (kcfg.name[0] != '\0') ? netif_get_by_name(kcfg.name) : netif_get_default();
            if (!nif) {
                regs->rax = (uint64_t)-19; /* -ENODEV */
                break;
            }

            if (kcfg.use_dhcp) {
                int res = netif_renew_dhcp(nif);
                regs->rax = (res == 0) ? 0 : (uint64_t)-110;
            } else {
                int res = netif_apply_static(nif, kcfg.ip_addr, kcfg.netmask, kcfg.gateway,
                                             kcfg.dns_primary, kcfg.dns_secondary);
                regs->rax = (uint64_t)res;
            }
            break;
        }

        case SYS_NET_PING: {
            net_ping_req_t* u_req = (net_ping_req_t*)regs->rdi;
            if (!u_req) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (!is_valid_user_ptr(u_req, sizeof(net_ping_req_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            net_ping_req_t kreq;
            if (is_user_call) {
                if (copy_from_user64(&kreq, u_req, sizeof(kreq)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(&kreq, u_req, sizeof(kreq));
            }

            if (kreq.count == 0) kreq.count = 4;
            if (kreq.count > 10) kreq.count = 10;
            if (kreq.timeout_ms == 0) kreq.timeout_ms = 1000;

            ping_stats_t pstats;
            memset(&pstats, 0, sizeof(pstats));
            int res = icmp64_ping(kreq.target_ip, kreq.count, kreq.timeout_ms, &pstats);

            kreq.transmitted = pstats.packets_transmitted;
            kreq.received = pstats.packets_received;
            kreq.loss_pct = pstats.packet_loss_pct;
            kreq.min_rtt_ms = pstats.min_rtt_ms;
            kreq.max_rtt_ms = pstats.max_rtt_ms;
            kreq.avg_rtt_ms = pstats.avg_rtt_ms;

            if (is_user_call) {
                if (copy_to_user64(u_req, &kreq, sizeof(kreq)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_req, &kreq, sizeof(kreq));
            }

            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_NET_DNS_LOOKUP: {
            net_dns_req_t* u_req = (net_dns_req_t*)regs->rdi;
            if (!u_req) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (!is_valid_user_ptr(u_req, sizeof(net_dns_req_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            net_dns_req_t kreq;
            if (is_user_call) {
                if (copy_from_user64(&kreq, u_req, sizeof(kreq)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(&kreq, u_req, sizeof(kreq));
            }

            kreq.domain[sizeof(kreq.domain) - 1] = '\0';
            if (kreq.timeout_ms == 0) kreq.timeout_ms = 2000;

            uint8_t ip_res[4] = {0};
            uint64_t t0 = scheduler64_get_ticks();
            int res = dns_lookup_ex(kreq.domain, kreq.dns_server, kreq.timeout_ms, ip_res);
            uint64_t t1 = scheduler64_get_ticks();

            memcpy(kreq.ip_out, ip_res, 4);
            kreq.rcode = res;
            kreq.rtt_ms = (uint32_t)((t1 - t0) * 10);

            if (is_user_call) {
                if (copy_to_user64(u_req, &kreq, sizeof(kreq)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_req, &kreq, sizeof(kreq));
            }

            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_NET_CONNS: {
            net_conn_info_t* u_conns = (net_conn_info_t*)regs->rdi;
            int max_conns = (int)regs->rsi;
            if (!u_conns || max_conns <= 0) {
                regs->rax = (uint64_t)-22;
                break;
            }
            if (max_conns > 32) max_conns = 32;
            if (!is_valid_user_ptr(u_conns, max_conns * sizeof(net_conn_info_t), is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            net_conn_info_t kconns[32];
            int count = socket64_get_connections(kconns, max_conns);

            if (count > 0) {
                if (is_user_call) {
                    if (copy_to_user64(u_conns, kconns, count * sizeof(net_conn_info_t)) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    memcpy(u_conns, kconns, count * sizeof(net_conn_info_t));
                }
            }

            regs->rax = (uint64_t)count;
            break;
        }

        case SYS_NET_DHCP_RENEW: {
            const char* u_ifname = (const char*)regs->rdi;
            /* Authorization check: UID must be 0 (root/administrator) */
            if (cur && cur->uid != 0) {
                regs->rax = (uint64_t)-1; /* -EPERM */
                break;
            }
            if (u_ifname && !is_valid_user_ptr(u_ifname, 1, is_user_call)) {
                regs->rax = (uint64_t)-14;
                break;
            }

            char kifname[16] = {0};
            if (u_ifname) {
                if (is_user_call) {
                    if (copy_from_user64(kifname, u_ifname, sizeof(kifname) - 1) != 0) {
                        regs->rax = (uint64_t)-14;
                        break;
                    }
                } else {
                    strncpy(kifname, u_ifname, sizeof(kifname) - 1);
                }
            }

            netif_t* nif = (kifname[0] != '\0') ? netif_get_by_name(kifname) : netif_get_default();
            if (!nif) {
                regs->rax = (uint64_t)-19;
                break;
            }

            int res = netif_renew_dhcp(nif);
            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_SETUID: {
            uint32_t new_uid = (uint32_t)regs->rdi;
            int res = process64_setuid(new_uid);
            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_GETUID: {
            regs->rax = (uint64_t)process64_getuid();
            break;
        }

        case SYS_DEV_GET_COUNT: {
            regs->rax = (uint64_t)devmgr64_get_device_count();
            break;
        }

        case SYS_DEV_GET_INFO: {
            uint32_t dev_id = (uint32_t)regs->rdi;
            dev_info_user_t* u_info = (dev_info_user_t*)regs->rsi;

            if (!u_info || !is_valid_user_ptr(u_info, sizeof(dev_info_user_t), is_user_call)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            device_node_t* dev = devmgr64_get_device(dev_id);
            if (!dev) {
                regs->rax = (uint64_t)-19; /* -ENODEV */
                break;
            }

            dev_info_user_t kinfo;
            memset(&kinfo, 0, sizeof(kinfo));
            kinfo.device_id      = dev->device_id;
            kinfo.parent_id      = dev->parent_id;
            strncpy(kinfo.name, dev->name, sizeof(kinfo.name) - 1);
            strncpy(kinfo.description, dev->description, sizeof(kinfo.description) - 1);
            kinfo.bus_type       = (uint32_t)dev->bus_type;
            kinfo.device_class   = (uint32_t)dev->device_class;
            kinfo.subclass       = dev->subclass;
            kinfo.prog_if        = dev->prog_if;
            kinfo.vendor_id      = dev->vendor_id;
            kinfo.device_id_code = dev->device_id_code;
            kinfo.has_pci        = dev->has_pci ? 1 : 0;
            kinfo.pci_bus        = dev->pci_bus;
            kinfo.pci_slot       = dev->pci_slot;
            kinfo.pci_func       = dev->pci_func;
            strncpy(kinfo.acpi_hid, dev->acpi_hid, sizeof(kinfo.acpi_hid) - 1);
            kinfo.state          = (uint32_t)dev->state;
            strncpy(kinfo.driver_name, dev->driver_name, sizeof(kinfo.driver_name) - 1);
            kinfo.driver_bound   = dev->driver_bound ? 1 : 0;
            kinfo.resource_count = dev->resource_count;
            strncpy(kinfo.diagnostic_msg, dev->diagnostic_msg, sizeof(kinfo.diagnostic_msg) - 1);
            kinfo.error_code     = dev->error_code;

            if (is_user_call) {
                if (copy_to_user64(u_info, &kinfo, sizeof(kinfo)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_info, &kinfo, sizeof(kinfo));
            }

            regs->rax = 0; /* Success */
            break;
        }

        case SYS_DEV_GET_RESRC: {
            uint32_t dev_id   = (uint32_t)regs->rdi;
            uint32_t res_idx  = (uint32_t)regs->rsi;
            dev_res_user_t* u_res = (dev_res_user_t*)regs->rdx;

            if (!u_res || !is_valid_user_ptr(u_res, sizeof(dev_res_user_t), is_user_call)) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }

            device_node_t* dev = devmgr64_get_device(dev_id);
            if (!dev) {
                regs->rax = (uint64_t)-19; /* -ENODEV */
                break;
            }

            if (res_idx >= dev->resource_count) {
                regs->rax = (uint64_t)-22; /* -EINVAL */
                break;
            }

            uint32_t r_id = dev->resource_indices[res_idx];
            device_resource_t* r = devmgr64_get_resource(r_id);
            if (!r) {
                regs->rax = (uint64_t)-2; /* -ENOENT */
                break;
            }

            dev_res_user_t kres;
            memset(&kres, 0, sizeof(kres));
            kres.resource_id  = r->resource_id;
            kres.owner_dev_id = r->owner_dev_id;
            kres.type         = (uint32_t)r->type;
            strncpy(kres.name, r->name, sizeof(kres.name) - 1);
            kres.is_allocated = r->in_use ? 1 : 0;

            if (r->type == RES_TYPE_MMIO) {
                kres.base      = r->u.mmio.phys_base;
                kres.length    = r->u.mmio.length;
                kres.virt_addr = r->u.mmio.virt_addr;
                kres.extra1    = r->u.mmio.cache_policy;
            } else if (r->type == RES_TYPE_BAR) {
                kres.base      = r->u.bar.base_addr;
                kres.length    = r->u.bar.size;
                kres.extra1    = (uint32_t)r->u.bar.bar_index;
                kres.extra2    = (uint32_t)r->u.bar.bar_type;
            } else if (r->type == RES_TYPE_IRQ) {
                kres.base      = (uint64_t)r->u.irq.vector;
                kres.extra1    = (uint32_t)r->u.irq.trigger_mode;
                kres.extra2    = (uint32_t)r->u.irq.polarity;
            } else if (r->type == RES_TYPE_DMA) {
                kres.base      = r->u.dma.phys_addr;
                kres.length    = r->u.dma.length;
                kres.extra1    = r->u.dma.alignment;
                kres.extra2    = (uint32_t)r->u.dma.address_width;
            }

            if (is_user_call) {
                if (copy_to_user64(u_res, &kres, sizeof(kres)) != 0) {
                    regs->rax = (uint64_t)-14;
                    break;
                }
            } else {
                memcpy(u_res, &kres, sizeof(kres));
            }

            regs->rax = 0; /* Success */
            break;
        }

        case SYS_DEV_CONTROL: {
            /* Privilege check: root only */
            if (cur && cur->uid != 0) {
                regs->rax = (uint64_t)-1; /* -EPERM */
                break;
            }
            uint32_t dev_id = (uint32_t)regs->rdi;
            uint32_t cmd    = (uint32_t)regs->rsi;
            (void)dev_id;
            (void)cmd;
            /* Safe stub returning 0 for root */
            regs->rax = 0;
            break;
        }

        /* Power Management Syscalls (Sprint 7 Phase 2) */
        case SYS_POWER_SHUTDOWN: {
            /* Privilege check: root only (UID 0) */
            if (cur && cur->uid != 0) {
                regs->rax = (uint64_t)-1; /* -EPERM */
                break;
            }
            int res = power64_shutdown();
            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_POWER_REBOOT: {
            /* Privilege check: root only (UID 0) */
            if (cur && cur->uid != 0) {
                regs->rax = (uint64_t)-1; /* -EPERM */
                break;
            }
            int res = power64_reboot();
            regs->rax = (uint64_t)res;
            break;
        }

        case SYS_POWER_GET_CAPS: {
            void* u_caps = (void*)regs->rdi;
            if (is_user_call && !syscall64_validate_user_ptr(u_caps, sizeof(power_caps_t))) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }
            power_caps_t caps;
            int res = power64_get_capabilities(&caps);
            if (res == 0) {
                memcpy(u_caps, &caps, sizeof(power_caps_t));
                regs->rax = 0;
            } else {
                regs->rax = (uint64_t)res;
            }
            break;
        }

        case SYS_POWER_STATUS: {
            void* u_stat = (void*)regs->rdi;
            if (is_user_call && !syscall64_validate_user_ptr(u_stat, sizeof(power_status_t))) {
                regs->rax = (uint64_t)-14; /* -EFAULT */
                break;
            }
            power_status_t status;
            int res = power64_get_status(&status);
            if (res == 0) {
                memcpy(u_stat, &status, sizeof(power_status_t));
                regs->rax = 0;
            } else {
                regs->rax = (uint64_t)res;
            }
            break;
        }

        default:
            serial64_printf("[SYSCALL64] Unknown Syscall %d from PID %d!\n", sys_num, cur ? cur->pid : 0);
            regs->rax = (uint64_t)-38; /* -ENOSYS */
            break;
    }
}
