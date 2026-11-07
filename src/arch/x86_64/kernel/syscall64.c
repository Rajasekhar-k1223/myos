#include "syscall64.h"
#include "process64.h"
#include "scheduler64.h"
#include "elf64.h"
#include "../cpu/cpu64.h"
#include "../memory/vmm64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "shared/vfs/vfs.h"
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
                vfs64_close(cur->fds[fd].vfs_fd);
                cur->fds[fd].used = false;
                cur->fds[fd].vfs_fd = -1;
                regs->rax = 0;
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

        default:
            serial64_printf("[SYSCALL64] Unknown Syscall %d from PID %d!\n", sys_num, cur ? cur->pid : 0);
            regs->rax = (uint64_t)-38; /* -ENOSYS */
            break;
    }
}
