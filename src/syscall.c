#include "syscall.h"
#include "acpi.h"
#include "idt.h"
#include "kernel.h"
#include "task.h"
#include "elf.h"
#include "fat16.h"
#include "pmm.h"
#include "paging.h"
#include "io.h"
#include "string.h"
#include "tar.h"
#include "pipe.h"

/* Initialize COM1 explicitly before any boot diagnostics use it. Some
 * emulators and firmware leave the UART line-control state unconfigured. */
void com1_init(void) {
    outb(0x3F9, 0x00); /* Disable UART interrupts. */
    outb(0x3FB, 0x80); /* Enable divisor latch. */
    outb(0x3F8, 0x03); /* 38400 baud with a 115200 Hz base clock. */
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03); /* 8 data bits, no parity, one stop bit. */
    outb(0x3FA, 0xC7); /* Enable and clear FIFO. */
    outb(0x3FC, 0x0B); /* DTR, RTS, and OUT2. */
}

// Write characters to COM1 serial port for debugging
void com1_write(const char* buf, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        while ((inb(0x3F8 + 5) & 0x20) == 0);
        outb(0x3F8, buf[i]);
    }
}
struct open_file {
    uint8_t used;
    int is_pipe;
    pipe_t* pipe_ptr;
    int pipe_read_end;
    const uint8_t* ptr;
    size_t size;
    size_t offset;
};
static struct open_file open_files[16] = {0};

/* Copy a bounded NUL-terminated string from user memory before passing it to
 * kernel subsystems. Reject unmapped/supervisor pages and unterminated input. */
static int copy_user_cstring(char* dst, uint32_t capacity, uint32_t user_src) {
    if (!dst || capacity == 0 || user_src == 0) return 0;
    for (uint32_t i = 0; i < capacity; ++i) {
        uint64_t address = (uint64_t)user_src + i;
        if (address > 0xFFFFFFFFULL ||
            !paging_user_range_readable((uint32_t)address, 1u))
            return 0;
        dst[i] = *(const volatile char*)(uintptr_t)(uint32_t)address;
        if (dst[i] == '\0') return 1;
    }
    dst[capacity - 1u] = '\0';
    return 0;
}

// System call handler
static void syscall_handler(struct registers* regs) {
    extern void syscall_handler_dbg(struct registers* regs);
    // syscall_handler_dbg(regs);
    
    uint32_t syscall_no = regs->eax;

    switch (syscall_no) {
        case 0: { // sys_print (legacy null-terminated string)
            char msg[256];
            if (!copy_user_cstring(msg, sizeof(msg), regs->ebx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
            terminal_writestring(msg);
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            com1_write(msg, strlen(msg));
            break;
        }
        case 1: { // sys_exit
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
            terminal_writestring("[Syscall] Process exited.\n");
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            com1_write("[sys_exit]\n", 11);
            task_exit();
            break;
        }
        case 2: { // sys_fork
            regs->eax = task_fork(regs);
            break;
        }
        case 3: { // sys_exec
            char path[128];
            char args[256];
            if (!copy_user_cstring(path, sizeof(path), regs->ebx) ||
                (regs->ecx && !copy_user_cstring(args, sizeof(args), regs->ecx))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = task_exec(path, regs->ecx ? args : 0, regs);
            break;
        }
        case 4: { // sys_read_file(name, buf, max_size) -> bytes_read
            char name[128];
            uint8_t* buf = (uint8_t*)(uintptr_t)regs->ecx;
            uint32_t max_size = regs->edx;
            if (!copy_user_cstring(name, sizeof(name), regs->ebx) ||
                !buf || max_size > 0x01000000u ||
                !paging_user_range_writable(regs->ecx, max_size)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            int n = fat16_read_file(name, buf, max_size);
            regs->eax = (uint32_t)n;
            break;
        }
        case 5: { // sys_write_file(name, buf, size) -> bytes_written
            char name[128];
            const uint8_t* buf = (const uint8_t*)(uintptr_t)regs->ecx;
            uint32_t size = regs->edx;
            if (!copy_user_cstring(name, sizeof(name), regs->ebx) ||
                (!buf && size) || size > 0x01000000u ||
                !paging_user_range_readable(regs->ecx, size)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            int n = fat16_write_file(name, buf, size);
            regs->eax = (uint32_t)n;
            break;
        }
        case 6: { // sys_mmap(size) -> user_vaddr
            uint32_t size = regs->ebx;
            task_t* cur_mmap = task_current();
            if (!size || !cur_mmap || !cur_mmap->page_directory) {
                regs->eax = 0;
                break;
            }

            uint32_t ret = cur_mmap->mmap_next;
            uint64_t map_bytes = ((uint64_t)size + 4095u) & ~4095ULL;
            uint64_t map_end = (uint64_t)ret + map_bytes;

            /* mmap occupies [0x40000000, 0x50000000); brk starts at the
             * upper boundary. Reject overflow and overlap before allocating. */
            if (ret < 0x40000000u || map_bytes == 0 ||
                map_end > 0x50000000ULL || map_end > 0xFFFFFFFFULL) {
                regs->eax = 0;
                break;
            }

            uint32_t pages = (uint32_t)(map_bytes / PMM_FRAME_SIZE);
            uint32_t mapped_pages = 0;
            int map_ok = 1;
            for (uint32_t i = 0; i < pages; ++i) {
                uint32_t virt = ret + i * PMM_FRAME_SIZE;
                if (paging_is_user_page_mapped(virt)) {
                    map_ok = 0;
                    break;
                }

                void* frame = pmm_alloc_frame();
                if (!frame) {
                    map_ok = 0;
                    break;
                }
                memset(frame, 0, PMM_FRAME_SIZE);
                if (!paging_try_map_page(virt, (uint32_t)(uintptr_t)frame, 7u)) {
                    pmm_free_frame(frame);
                    map_ok = 0;
                    break;
                }
                ++mapped_pages;
            }

            if (!map_ok) {
                while (mapped_pages) {
                    --mapped_pages;
                    (void)paging_unmap_user_page(
                        ret + mapped_pages * PMM_FRAME_SIZE, 1);
                }
                regs->eax = 0;
                break;
            }

            cur_mmap->mmap_next = (uint32_t)map_end;
            regs->eax = ret;
            break;
        }
        case 7: { // sys_write_buf(buf, len) — length-aware console write
            const char* buf = (const char*)(uintptr_t)regs->ebx;
            uint32_t len = regs->ecx;
            if (!buf || len == 0) break;
            if (!paging_user_range_readable(regs->ebx, len)) {
                regs->eax = (uint32_t)-1;
                break;
            }

            // Write to terminal in bright white so it stands out
            terminal_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
            for (uint32_t i = 0; i < len; i++) {
                terminal_putchar(buf[i]);
            }
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            com1_write(buf, len);
            break;
        }
        case 8: { // sys_open(path, flags)
            char path[128];
            if (!copy_user_cstring(path, sizeof(path), regs->ebx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            int fd = -1;
            for (int i = 3; i < 16; i++) { // Reserve 0,1,2
                if (!open_files[i].used) {
                    fd = i;
                    break;
                }
            }
            if (fd == -1) { regs->eax = -1; break; }
            
            size_t file_size;
            void* ptr = tar_get_file(path, &file_size);
            if (!ptr) {
                regs->eax = -1;
                break;
            }
            
            open_files[fd].used = 1;
            open_files[fd].is_pipe = 0;
            open_files[fd].ptr = (const uint8_t*)ptr;
            open_files[fd].size = file_size;
            open_files[fd].offset = 0;
            regs->eax = fd;
            break;
        }
        case 9: { // sys_read(fd, buf, count)
            int fd = (int)regs->ebx;
            uint8_t* buf = (uint8_t*)(uintptr_t)regs->ecx;
            uint32_t count = regs->edx;
            if ((!buf && count) ||
                !paging_user_range_writable(regs->ecx, count)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            
            if (fd < 0 || fd >= 16 || !open_files[fd].used) {
                regs->eax = -1;
                break;
            }
            
            if (open_files[fd].is_pipe) {
                if (!open_files[fd].pipe_read_end) { regs->eax = -1; break; }
                regs->eax = pipe_read(open_files[fd].pipe_ptr, buf, count);
                break;
            }
            
            size_t remain = open_files[fd].size - open_files[fd].offset;
            size_t to_read = (count < remain) ? count : remain;
            
            if (to_read > 0) {
                memcpy(buf, open_files[fd].ptr + open_files[fd].offset, to_read);
                open_files[fd].offset += to_read;
            }
            regs->eax = to_read;
            break;
        }
        case 10: { // sys_close(fd)
            int fd = (int)regs->ebx;
            if (fd >= 0 && fd < 16 && open_files[fd].used) {
                if (open_files[fd].is_pipe) {
                    if (open_files[fd].pipe_read_end) pipe_close_read(open_files[fd].pipe_ptr);
                    else pipe_close_write(open_files[fd].pipe_ptr);
                }
                open_files[fd].used = 0;
                regs->eax = 0;
            } else {
                regs->eax = -1;
            }
            break;
        }
        case 11: { // sys_getpid()
            regs->eax = task_getpid();
            break;
        }
        case 12: { // sys_waitpid(pid)
            int pid = (int)regs->ebx;
            regs->eax = task_waitpid(pid);
            break;
        }
        case 13: { // sys_sbrk(increment)
            int32_t inc = (int32_t)regs->ebx;
            task_t* cur_brk = task_current();
            if (!cur_brk || !cur_brk->page_directory) {
                regs->eax = (uint32_t)-1;
                break;
            }

            uint32_t old_brk = cur_brk->brk;
            if (inc == 0) {
                regs->eax = old_brk;
                break;
            }

            int64_t new_brk64 = (int64_t)(uint64_t)old_brk + (int64_t)inc;
            /* Keep the process heap between its fixed base and the reserved
             * user stack. Never let signed increments wrap the 32-bit VA. */
            if (new_brk64 < 0x50000000LL ||
                new_brk64 > 0xAFFFE000LL) {
                regs->eax = (uint32_t)-1;
                break;
            }

            uint32_t new_brk = (uint32_t)new_brk64;
            uint32_t old_page_end =
                (old_brk + 0xFFFu) & ~0xFFFu;
            uint32_t new_page_end =
                (new_brk + 0xFFFu) & ~0xFFFu;

            if (inc > 0) {
                uint32_t mapped_pages = 0;
                int grow_ok = 1;
                for (uint32_t page = old_page_end;
                     page < new_page_end; page += PMM_FRAME_SIZE) {
                    if (paging_is_user_page_mapped(page)) {
                        grow_ok = 0;
                        break;
                    }
                    void* frame = pmm_alloc_frame();
                    if (!frame) {
                        grow_ok = 0;
                        break;
                    }
                    memset(frame, 0, PMM_FRAME_SIZE);
                    if (!paging_try_map_page(page,
                            (uint32_t)(uintptr_t)frame, 7u)) {
                        pmm_free_frame(frame);
                        grow_ok = 0;
                        break;
                    }
                    ++mapped_pages;
                }
                if (!grow_ok) {
                    while (mapped_pages) {
                        --mapped_pages;
                        (void)paging_unmap_user_page(
                            old_page_end + mapped_pages * PMM_FRAME_SIZE, 1);
                    }
                    regs->eax = (uint32_t)-1;
                    break;
                }
            } else {
                /* Release whole pages no longer covered by the reduced
                 * program break. The partially retained final page stays. */
                for (uint32_t page = new_page_end;
                     page < old_page_end; page += PMM_FRAME_SIZE)
                    (void)paging_unmap_user_page(page, 1);
            }

            cur_brk->brk = new_brk;
            regs->eax = old_brk;
            break;
        }
        case 14: { // sys_sleep(ms)
            uint32_t ms = regs->ebx;
            task_sleep(ms);
            regs->eax = 0;
            break;
        }
        case 15: { // sys_gettimeofday(tv)
            // Just return system ticks for now
            extern uint32_t pit_get_ticks(void);
            regs->eax = pit_get_ticks() * 10; // Convert 100Hz ticks to ms roughly
            break;
        }
        case 16: { // sys_stat(path, statbuf)
            char path[128];
            uint32_t* statbuf = (uint32_t*)(uintptr_t)regs->ecx;
            if (copy_user_cstring(path, sizeof(path), regs->ebx) &&
                statbuf && paging_user_range_writable(regs->ecx, 4u)) {
                size_t sz = 0;
                if (tar_get_file(path, &sz)) {
                    statbuf[0] = sz; // size
                    regs->eax = 0;
                    break;
                }
            }
            regs->eax = -1;
            break;
        }
        case 17: { // sys_pipe(pipefd)
            int* pipefd = (int*)(uintptr_t)regs->ebx;
            if (!pipefd || !paging_user_range_writable(regs->ebx, 2u * sizeof(int))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            int fd1 = -1, fd2 = -1;
            for (int i = 3; i < 16; i++) {
                if (!open_files[i].used) {
                    if (fd1 == -1) fd1 = i;
                    else if (fd2 == -1) { fd2 = i; break; }
                }
            }
            if (fd1 == -1 || fd2 == -1) { regs->eax = -1; break; }
            
            pipe_t* p = (pipe_t*)pmm_alloc_frame();
            if (!p) { regs->eax = -1; break; }
            memset(p, 0, 4096);
            pipe_create(p);
            
            open_files[fd1].used = 1; open_files[fd1].is_pipe = 1;
            open_files[fd1].pipe_ptr = p; open_files[fd1].pipe_read_end = 1;
            
            open_files[fd2].used = 1; open_files[fd2].is_pipe = 1;
            open_files[fd2].pipe_ptr = p; open_files[fd2].pipe_read_end = 0;
            
            pipefd[0] = fd1;
            pipefd[1] = fd2;
            regs->eax = 0;
            break;
        }
        case 18: { // sys_dup2(oldfd, newfd)
            int oldfd = (int)regs->ebx;
            int newfd = (int)regs->ecx;
            if (oldfd < 0 || oldfd >= 16 || !open_files[oldfd].used) { regs->eax = -1; break; }
            if (newfd < 0 || newfd >= 16) { regs->eax = -1; break; }
            if (oldfd == newfd) { regs->eax = newfd; break; }
            
            if (open_files[newfd].used) {
                if (open_files[newfd].is_pipe) {
                    if (open_files[newfd].pipe_read_end) pipe_close_read(open_files[newfd].pipe_ptr);
                    else pipe_close_write(open_files[newfd].pipe_ptr);
                }
            }
            open_files[newfd] = open_files[oldfd];
            regs->eax = newfd;
            break;
        }
        case 19: { // sys_write(fd, buf, count)
            int fd = (int)regs->ebx;
            const uint8_t* buf = (const uint8_t*)(uintptr_t)regs->ecx;
            uint32_t count = regs->edx;
            if ((!buf && count) || !paging_user_range_readable(regs->ecx, count)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            
            if (fd == 1 || fd == 2) {
                if (!open_files[fd].used) {
                    terminal_setcolor(vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
                    for (uint32_t i = 0; i < count; i++) terminal_putchar(buf[i]);
                    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
                    com1_write((const char*)buf, count);
                    regs->eax = count;
                    break;
                }
            }
            if (fd < 0 || fd >= 16 || !open_files[fd].used) {
                regs->eax = -1;
                break;
            }
            if (open_files[fd].is_pipe) {
                if (open_files[fd].pipe_read_end) { regs->eax = -1; break; } // Cannot write to read end
                regs->eax = pipe_write(open_files[fd].pipe_ptr, buf, count);
                break;
            }
            // Cannot write to TAR files, so if it's a file, just fail or return 0 for now.
            // Unless it's a pipe.
            regs->eax = -1;
            break;
        }
        case 20: { // sys_kill(pid, sig)
            int pid = (int)regs->ebx;
            int sig = (int)regs->ecx;
            if (sig < 0 || sig > 31) { regs->eax = -1; break; }
            int found = 0;
            for (int i=0; i<MAX_TASKS; i++) {
                if (tasks[i].id == (uint32_t)pid && tasks[i].state != TASK_DEAD) {
                    tasks[i].pending_signals |= (1 << sig);
                    if (tasks[i].state == TASK_SLEEPING) tasks[i].state = TASK_READY; // Wake up
                    found = 1;
                    break;
                }
            }
            regs->eax = found ? 0 : -1;
            break;
        }
        case 21: { // sys_sigaction(sig, handler)
            int sig = (int)regs->ebx;
            uint32_t handler = regs->ecx;
            if (sig < 0 || sig > 31 ||
                (handler && !paging_user_range_readable(handler, 1))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            task_t* cur = task_current();
            if (!cur) { regs->eax = (uint32_t)-1; break; }
            cur->sig_handlers[sig] = handler;
            regs->eax = 0;
            break;
        }
        case 22: { // sys_sigreturn()
            // We are called by the signal trampoline to return to normal execution.
            task_t* cur = task_current();
            // The user stack points to a struct containing: [signum, old_eip, old_eflags]
            // Let's assume the trampoline called us with arguments on the stack, or we just read the stack.
            // Wait, an easier way: the kernel stored the old IRET frame somewhere?
            // Actually, we can just read from the user stack!
            // EBP/ESP points to the user stack inside the kernel due to syscall interrupt.
            // User stack is at regs->useresp.
            uint32_t* ustack = (uint32_t*)(uintptr_t)regs->useresp;
            if (!paging_user_range_readable(regs->useresp, 4u * sizeof(uint32_t))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            // ustack[0] = return address of sys_sigreturn (which is in the trampoline)
            // ustack[1] = old EIP
            // ustack[2] = old EFLAGS
            // ustack[3] = old ESP
            // Restore!
            regs->eip = ustack[1];
            regs->eflags = ustack[2];
            regs->useresp = ustack[3];
            cur->in_signal_handler = 0;
            break;
        }
        case 23: { // sys_ioctl(fd, request, arg)
            int      _fd  = (int)regs->ebx;   (void)_fd;
            uint32_t _req = regs->ecx;
            void*    _arg = (void*)(uintptr_t)regs->edx;
            if (_req == 0x5413) { // TIOCGWINSZ
                uint16_t* ws = (uint16_t*)(uintptr_t)regs->edx;
                if (!ws || !paging_user_range_writable(regs->edx, 8u)) {
                    regs->eax = (uint32_t)-1;
                    break;
                }
                ws[0]=25; ws[1]=80; ws[2]=1024; ws[3]=768;
                regs->eax = 0;
            } else if (_req == 0x5414) { // TIOCSWINSZ
                regs->eax = 0;
            } else if (_req == 0x5401) { // TCGETS
                if (!_arg || !paging_user_range_writable(regs->edx, 60u)) {
                    regs->eax = (uint32_t)-1;
                    break;
                }
                memset(_arg, 0, 60);
                regs->eax = 0;
            } else if (_req == 0x5402 || _req == 0x5403) { // TCSETS / TCSETSW
                regs->eax = 0;
            } else if (_req == 0x541B) { // FIONREAD
                uint32_t* av = (uint32_t*)(uintptr_t)regs->edx;
                if (!av || !paging_user_range_writable(regs->edx, sizeof(uint32_t))) {
                    regs->eax = (uint32_t)-1;
                    break;
                }
                *av = 0;
                regs->eax = 0;
            } else if (_req == 0x5421) { // FIONBIO
                regs->eax = 0;
            } else {
                regs->eax = (uint32_t)-1;
            }
            break;
        }
        case 26: { // sys_msgget
            extern int ipc_msgget(int, int);
            regs->eax = (uint32_t)ipc_msgget((int)regs->ebx, (int)regs->ecx);
            break;
        }
        case 27: { // sys_msgsnd
            extern int ipc_msgsnd(int, const void*, uint32_t, int);
            if (!paging_user_range_readable(regs->ecx, regs->edx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)ipc_msgsnd((int)regs->ebx,
                            (const void*)(uintptr_t)regs->ecx, regs->edx, 0);
            break;
        }
        case 28: { // sys_msgrcv
            extern int ipc_msgrcv(int, void*, uint32_t, long, int);
            if (!paging_user_range_writable(regs->ecx, regs->edx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)ipc_msgrcv((int)regs->ebx,
                            (void*)(uintptr_t)regs->ecx, regs->edx, 0, 0);
            break;
        }
        case 29: { // sys_shmget
            extern int shm_get(int, uint32_t, int);
            regs->eax = (uint32_t)shm_get((int)regs->ebx, regs->ecx, (int)regs->edx);
            break;
        }
        case 30: { // sys_shmat
            extern void* shm_at(int, int);
            regs->eax = (uint32_t)(uintptr_t)shm_at((int)regs->ebx, (int)regs->ecx);
            break;
        }
        case 31: { // sys_socket(protocol)
            extern int raw_socket_open(int);
            regs->eax = (uint32_t)raw_socket_open((int)regs->ebx);
            break;
        }
        case 32: { // sys_send(fd, buf, len)
            extern int raw_socket_send(int, const uint8_t*, uint32_t);
            if (!paging_user_range_readable(regs->ecx, regs->edx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)raw_socket_send((int)regs->ebx,
                            (const uint8_t*)(uintptr_t)regs->ecx, regs->edx);
            break;
        }
        case 33: { // sys_recv(fd, buf, max_len)
            extern int raw_socket_recv(int, uint8_t*, uint32_t, uint32_t);
            if (!paging_user_range_writable(regs->ecx, regs->edx)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)raw_socket_recv((int)regs->ebx,
                            (uint8_t*)(uintptr_t)regs->ecx, regs->edx, 5000);
            break;
        }
        case 34: { // sys_sockclose(fd)
            extern void raw_socket_close(int);
            raw_socket_close((int)regs->ebx);
            regs->eax = 0;
            break;
        }
        case 35: { // sys_set_thread_area(tls_addr) — set GS base for TLS
            task_t* cur = task_current();
            uint32_t tls_addr = regs->ebx;
            if (!cur || (tls_addr &&
                !paging_user_range_writable(tls_addr, 1))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            cur->tls_base = tls_addr;
            regs->eax = 0;
            break;
        }
        case 24: { // sys_sched_setaffinity(pid, cpu)
            uint32_t pid = regs->ebx;
            int cpu = (int)regs->ecx; /* -1 = any, otherwise online CPU index */
            regs->eax = (uint32_t)-1;
            /* A process may adjust its own affinity, not another task's. */
            if (pid != task_getpid() ||
                cpu < -1 || (cpu >= 0 && cpu >= num_cores))
                break;
            task_t* cur = task_current();
            if (cur) {
                cur->affinity = cpu;
                regs->eax = 0;
            }
            break;
        }
        case 25: { // sys_sched_getaffinity(pid) -> returns affinity
            uint32_t pid = regs->ebx;
            regs->eax = (uint32_t)-1;
            for (int i = 0; i < MAX_TASKS; i++) {
                if (tasks[i].id == pid && tasks[i].state != TASK_DEAD) {
                    regs->eax = (uint32_t)tasks[i].affinity;
                    break;
                }
            }
            break;
        }
        case 36: { // sys_ls()
            extern void tar_ls(void);
            tar_ls();
            regs->eax = 0;
            break;
        }
        case 37: { // sys_mmap_fb
            extern uint32_t vesa_get_fb_addr(void);
            extern uint32_t vesa_get_fb_size(void);
            task_t* cur_mmap = task_current();
            uint32_t fb_phys = vesa_get_fb_addr();
            uint32_t fb_size = vesa_get_fb_size();
            if (!cur_mmap || !fb_phys || !fb_size) {
                regs->eax = 0;
                break;
            }

            uint32_t phys_base = fb_phys & ~0xFFFu;
            uint32_t offset = fb_phys & 0xFFFu;
            uint64_t map_bytes = ((uint64_t)fb_size + offset + 0xFFFu) &
                                 ~0xFFFULL;
            uint64_t map_end = (uint64_t)cur_mmap->mmap_next + map_bytes;
            uint64_t phys_end = (uint64_t)phys_base + map_bytes;
            if (cur_mmap->mmap_next < 0x40000000u ||
                map_end > 0x50000000ULL || map_end <= cur_mmap->mmap_next ||
                phys_end > 0x100000000ULL) {
                regs->eax = 0;
                break;
            }

            uint32_t ret = cur_mmap->mmap_next;
            uint32_t pages = (uint32_t)(map_bytes / PMM_FRAME_SIZE);
            uint32_t mapped = 0;
            int ok = 1;
            for (uint32_t i = 0; i < pages; ++i) {
                uint32_t virt = ret + i * PMM_FRAME_SIZE;
                uint32_t phys = phys_base + i * PMM_FRAME_SIZE;
                if (paging_is_user_page_mapped(virt) ||
                    !paging_try_map_page(virt, phys,
                        7u | PAGING_PAGE_BORROWED)) {
                    ok = 0;
                    break;
                }
                ++mapped;
            }
            if (!ok) {
                while (mapped) {
                    --mapped;
                    (void)paging_unmap_user_page(
                        ret + mapped * PMM_FRAME_SIZE, 0);
                }
                regs->eax = 0;
                break;
            }

            cur_mmap->mmap_next = (uint32_t)map_end;
            regs->eax = ret + offset;
            break;
        }
        case 38: { // sys_get_fb_info
            extern uint32_t vesa_width;
            extern uint32_t vesa_height;
            uint32_t* info = (uint32_t*)(uintptr_t)regs->ebx;
            if (info && paging_user_range_writable(regs->ebx, 4u * sizeof(uint32_t))) {
                info[0] = vesa_width;
                info[1] = vesa_height;
                info[2] = vesa_width * 4;
                info[3] = 32;
            }
            regs->eax = 0;
            break;
        }
        case 39: { // sys_read_event
            uint32_t type = regs->ebx;
            uint32_t* ev = (uint32_t*)(uintptr_t)regs->ecx;
            if (!ev || !paging_user_range_writable(regs->ecx, 3u * sizeof(uint32_t))) {
                regs->eax = 0;
                break;
            }
            if (type == 1 && ev) { // keyboard
                extern char keyboard_poll_char(void);
                ev[0] = (uint32_t)keyboard_poll_char();
                regs->eax = ev[0] ? 1 : 0;
            } else if (type == 2 && ev) { // mouse
                extern int32_t mouse_get_x(void);
                extern int32_t mouse_get_y(void);
                extern uint8_t mouse_get_buttons(void);
                ev[0] = (uint32_t)mouse_get_x();
                ev[1] = (uint32_t)mouse_get_y();
                ev[2] = (uint32_t)mouse_get_buttons();
                regs->eax = 1;
            } else {
                regs->eax = 0;
            }
            break;
        }
        case 40: { // sys_spawn(filename, args)
            char fname[128];
            char args[256];
            if (!copy_user_cstring(fname, sizeof(fname), regs->ebx) ||
                (regs->ecx && !copy_user_cstring(args, sizeof(args), regs->ecx))) {
                regs->eax = (uint32_t)-1;
                break;
            }
            extern int elf_load_and_run(const char*, const char*);
            regs->eax = (uint32_t)elf_load_and_run(fname, regs->ecx ? args : 0);
            break;
        }
        case 41: { // sys_getpid() — alias for apps
            regs->eax = (uint32_t)task_getpid();
            break;
        }
        case 42: { // sys_msgsnd2(qid, buf, size) — with type already in buf
            extern int ipc_msgsnd(int, const void*, uint32_t, int);
            int qid = (int)regs->ebx;
            const void* buf = (const void*)(uintptr_t)regs->ecx;
            uint32_t sz = regs->edx;
            if (!paging_user_range_readable(regs->ecx, sz)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)ipc_msgsnd(qid, buf, sz, 0);
            break;
        }
        case 43: { // sys_msgrcv2(qid, buf, size, type) — non-blocking
            extern int ipc_msgrcv(int, void*, uint32_t, long, int);
            int qid = (int)regs->ebx;
            void* buf = (void*)(uintptr_t)regs->ecx;
            uint32_t sz = regs->edx;
            long mtype = (long)regs->esi;
            if (!paging_user_range_writable(regs->ecx, sz)) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = (uint32_t)ipc_msgrcv(qid, buf, sz, mtype, 1); /* IPC_NOWAIT */
            break;
        }
        case 44: { // sys_mmap_audio()
            /* Map the aligned 64 KiB DMA buffer into this process's mmap
             * window as borrowed device memory; it is not PMM-owned. */
            extern uint8_t dma_buf[];
            task_t* cur_audio = task_current();
            uint32_t audio_phys = (uint32_t)(uintptr_t)dma_buf;
            if (!cur_audio || (audio_phys & (PMM_FRAME_SIZE - 1u))) {
                regs->eax = 0;
                break;
            }

            uint32_t virt = cur_audio->mmap_next;
            uint64_t map_end = (uint64_t)virt + 16u * PMM_FRAME_SIZE;
            if (virt < 0x40000000u || map_end > 0x50000000ULL) {
                regs->eax = 0;
                break;
            }

            uint32_t mapped = 0;
            int ok = 1;
            for (uint32_t i = 0; i < 16u; ++i) {
                uint32_t page = virt + i * PMM_FRAME_SIZE;
                if (paging_is_user_page_mapped(page) ||
                    !paging_try_map_page(page,
                        audio_phys + i * PMM_FRAME_SIZE,
                        7u | PAGING_PAGE_BORROWED)) {
                    ok = 0;
                    break;
                }
                ++mapped;
            }
            if (!ok) {
                while (mapped) {
                    --mapped;
                    (void)paging_unmap_user_page(
                        virt + mapped * PMM_FRAME_SIZE, 0);
                }
                regs->eax = 0;
                break;
            }

            cur_audio->mmap_next = (uint32_t)map_end;
            regs->eax = virt;
            break;
        }
        case 45: { // sys_audio_play(len, loop)
            extern int sb16_play_pcm(const uint8_t* samples, uint32_t num_samples, int loop);
            extern uint8_t dma_buf[];
            uint32_t length = regs->ebx;
            uint32_t loop = regs->ecx;
            /* The mapped DMA area is exactly 64 KiB. Never let userspace
             * request a playback length beyond that kernel-owned buffer. */
            if (length == 0 || length > 65536u || loop > 1u) {
                regs->eax = (uint32_t)-1;
                break;
            }
            regs->eax = sb16_play_pcm(dma_buf, length, (int)loop);
            break;
        }
        default:
            terminal_writestring("[Syscall] Unknown syscall: ");
            terminal_writedec(syscall_no);
            terminal_writestring("\n");
            break;
    }
}

void syscall_init(void) {
    register_interrupt_handler(128, syscall_handler); // INT 0x80
}
