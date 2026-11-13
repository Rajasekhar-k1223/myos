#include "process64.h"
#include "elf64.h"
#include "../memory/pmm64.h"
#include "../memory/vmm64.h"
#include "../cpu/gdt64.h"
#include "../cpu/cpu64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../net/socket64.h"
#include <string.h>

static process64_t g_process_table[MAX_PROCESSES];
static process64_t* g_current_proc = NULL;
static uint32_t g_next_pid = 1;

static void kernel_idle_loop(void) {
    while (1) {
        __asm__ volatile ("sti; hlt");
    }
}

void process64_init(void) {
    memset(g_process_table, 0, sizeof(g_process_table));
    g_current_proc = NULL;
    g_next_pid = 1;

    /* Initialize Kernel Idle Process (PID 0) */
    process64_t* idle = &g_process_table[0];
    idle->pid = 0;
    idle->ppid = 0;
    strcpy(idle->name, "kernel_idle");
    idle->state = PROCESS_STATE_RUNNING;
    idle->is_user = false;
    idle->cr3 = read_cr3();
    idle->cwd[0] = '/';
    idle->cwd[1] = '\0';
    idle->fds[0].used = true; /* stdin */
    idle->fds[1].used = true; /* stdout */
    idle->fds[2].used = true; /* stderr */

    void* idle_stack = (void*)pmm64_alloc_frame();
    pmm64_alloc_frame();
    idle->kernel_stack_base = (uint64_t)idle_stack;
    idle->kernel_stack_top = (uint64_t)idle_stack + 8192;
    idle->context.cs = 0x08;
    idle->context.ss = 0x10;
    idle->context.rflags = 0x202;
    idle->context.rip = (uint64_t)kernel_idle_loop;
    idle->context.rsp = idle->kernel_stack_top - 16;

    g_current_proc = idle;
    serial64_printf("[PROC64] Process manager initialized. PID 0 (kernel_idle) active.\n");
}

process64_t* process64_get(uint32_t pid) {
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (g_process_table[i].state != PROCESS_STATE_UNUSED && g_process_table[i].pid == pid) {
            return &g_process_table[i];
        }
    }
    return NULL;
}

process64_t* process64_get_current(void) {
    return g_current_proc;
}

void process64_set_current(process64_t* proc) {
    g_current_proc = proc;
    if (proc && proc->kernel_stack_top) {
        gdt64_set_kernel_stack(proc->kernel_stack_top);
    }
}

int process64_count(void) {
    int count = 0;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (g_process_table[i].state != PROCESS_STATE_UNUSED) {
            count++;
        }
    }
    return count;
}

process64_t* process64_get_by_index(int index) {
    if (index >= 0 && index < MAX_PROCESSES) {
        if (g_process_table[index].state != PROCESS_STATE_UNUSED) {
            return &g_process_table[index];
        }
    }
    return NULL;
}

static uint32_t allocate_pid(void) {
    for (int attempts = 0; attempts < 32768; attempts++) {
        uint32_t candidate = g_next_pid++;
        if (g_next_pid >= 32768) g_next_pid = 1;
        if (candidate == 0) continue;
        bool in_use = false;
        for (int i = 0; i < MAX_PROCESSES; i++) {
            if (g_process_table[i].state != PROCESS_STATE_UNUSED && g_process_table[i].pid == candidate) {
                in_use = true;
                break;
            }
        }
        if (!in_use) return candidate;
    }
    return 0;
}

static process64_t* allocate_pcb(void) {
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (g_process_table[i].state == PROCESS_STATE_UNUSED) {
            memset(&g_process_table[i], 0, sizeof(process64_t));
            return &g_process_table[i];
        }
    }
    return NULL;
}

process64_t* process64_create_user_from_mem(const char* name, const void* elf_data, size_t size, uint32_t ppid) {
    if (!name || !elf_data || size == 0) return NULL;

    process64_t* proc = allocate_pcb();
    if (!proc) {
        serial64_printf("[PROC64] Error: Process table full!\n");
        return NULL;
    }

    uint64_t* pml4 = vmm64_create_pml4();
    if (!pml4) {
        serial64_printf("[PROC64] Error: Failed to create PML4 for %s\n", name);
        return NULL;
    }

    uint64_t old_cr3 = read_cr3();
    vmm64_switch_pml4(vmm64_get_pml4());

    uint64_t entry_point = 0;
    uint64_t stack_top = 0;
    int err = elf64_load(elf_data, size, pml4, &entry_point, &stack_top);

    vmm64_switch_pml4(old_cr3);

    if (err != 0) {
        serial64_printf("[PROC64] Error: Failed to load ELF64 for %s (code %d)\n", name, err);
        pmm64_free_frame((uint64_t)pml4);
        return NULL;
    }

    /* Allocate 16 KiB kernel stack (4 pages) */
    void* kstack = (void*)pmm64_alloc_frame();
    pmm64_alloc_frame();
    pmm64_alloc_frame();
    pmm64_alloc_frame();
    if (!kstack) {
        serial64_printf("[PROC64] Error: Failed to allocate kernel stack for %s\n", name);
        return NULL;
    }

    proc->pid = allocate_pid();
    proc->ppid = ppid;
    strncpy(proc->name, name, sizeof(proc->name) - 1);
    proc->state = PROCESS_STATE_READY;
    proc->is_user = true;
    proc->cr3 = (uint64_t)pml4;
    proc->kernel_stack_base = (uint64_t)kstack;
    proc->kernel_stack_top = (uint64_t)kstack + PROCESS_STACK_SIZE;
    proc->user_stack_top = stack_top;
    proc->entry_point = entry_point;
    proc->uid = 0;
    proc->gid = 0;
    strcpy(proc->cwd, "/");

    /* Default standard descriptors (0=stdin, 1=stdout, 2=stderr) */
    proc->fds[0].used = true;
    proc->fds[1].used = true;
    proc->fds[2].used = true;

    /* Initialize initial register context for Ring 3 */
    memset(&proc->context, 0, sizeof(registers64_t));
    proc->context.rip = entry_point;
    proc->context.cs = 0x1B;  /* User Code (0x18 | 3) */
    proc->context.rflags = 0x202; /* IF=1 */
    proc->context.rsp = stack_top;
    proc->context.ss = 0x23;  /* User Data (0x20 | 3) */

    serial64_printf("[PROC64] Created User Process '%s' (PID %d, PPID %d, RIP 0x%x, RSP 0x%x, CR3 0x%x)\n",
                    proc->name, proc->pid, proc->ppid, proc->entry_point, proc->user_stack_top, proc->cr3);

    return proc;
}

process64_t* process64_create_user(const char* name, const char* vfs_path, uint32_t ppid) {
    if (!name || !vfs_path) return NULL;

    process64_t* proc = allocate_pcb();
    if (!proc) {
        serial64_printf("[PROC64] Error: Process table full!\n");
        return NULL;
    }

    uint64_t* pml4 = vmm64_create_pml4();
    if (!pml4) {
        serial64_printf("[PROC64] Error: Failed to create PML4 for %s\n", name);
        return NULL;
    }

    uint64_t old_cr3 = read_cr3();
    vmm64_switch_pml4(vmm64_get_pml4());

    uint64_t entry_point = 0;
    uint64_t stack_top = 0;
    int err = elf64_load_from_vfs(vfs_path, pml4, &entry_point, &stack_top);

    vmm64_switch_pml4(old_cr3);

    if (err != 0) {
        serial64_printf("[PROC64] Error: Failed to load ELF64 from %s (code %d)\n", vfs_path, err);
        pmm64_free_frame((uint64_t)pml4);
        return NULL;
    }

    /* Allocate 16 KiB kernel stack */
    void* kstack = (void*)pmm64_alloc_frame();
    pmm64_alloc_frame();
    pmm64_alloc_frame();
    pmm64_alloc_frame();
    if (!kstack) {
        serial64_printf("[PROC64] Error: Failed to allocate kernel stack for %s\n", name);
        return NULL;
    }

    proc->pid = allocate_pid();
    proc->ppid = ppid;
    strncpy(proc->name, name, sizeof(proc->name) - 1);
    proc->state = PROCESS_STATE_READY;
    proc->is_user = true;
    proc->cr3 = (uint64_t)pml4;
    proc->kernel_stack_base = (uint64_t)kstack;
    proc->kernel_stack_top = (uint64_t)kstack + PROCESS_STACK_SIZE;
    proc->user_stack_top = stack_top;
    proc->entry_point = entry_point;
    proc->uid = 0;
    proc->gid = 0;
    strcpy(proc->cwd, "/");

    proc->fds[0].used = true;
    proc->fds[1].used = true;
    proc->fds[2].used = true;

    memset(&proc->context, 0, sizeof(registers64_t));
    proc->context.rip = entry_point;
    proc->context.cs = 0x1B;
    proc->context.rflags = 0x202;
    proc->context.rsp = stack_top;
    proc->context.ss = 0x23;

    serial64_printf("[PROC64] Created User Process '%s' (PID %d) from '%s' (RIP 0x%x, RSP 0x%x)\n",
                    proc->name, proc->pid, vfs_path, proc->entry_point, proc->user_stack_top);

    return proc;
}

void process64_exit(int code) {
    if (!g_current_proc || g_current_proc->pid == 0) {
        serial64_printf("[PROC64] Cannot exit PID 0!\n");
        return;
    }

    if (g_current_proc->pid == 1) {
        serial64_printf("\n[KERNEL PANIC] Fatal: init (PID 1) exited with code %d!\n", code);
        fbconsole64_printf("\n*** KERNEL PANIC: init (PID 1) exited with code %d! Halting. ***\n", code);
        while (1) {
            __asm__ volatile ("cli; hlt");
        }
    }

    g_current_proc->exit_code = code;
    g_current_proc->state = PROCESS_STATE_ZOMBIE;
    serial64_printf("[PROC64] Process '%s' (PID %d) exited with code %d\n",
                    g_current_proc->name, g_current_proc->pid, code);

    /* Close all open descriptors and sockets */
    for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
        if (g_current_proc->fds[i].used) {
            if (g_current_proc->fds[i].is_socket) {
                socket64_close(g_current_proc->fds[i].socket_id);
            } else if (g_current_proc->fds[i].vfs_fd >= 0) {
                vfs64_close(g_current_proc->fds[i].vfs_fd);
            }
            g_current_proc->fds[i].used = false;
            g_current_proc->fds[i].vfs_fd = -1;
            g_current_proc->fds[i].is_socket = false;
            g_current_proc->fds[i].socket_id = -1;
        }
    }
    socket64_close_all_for_pid(g_current_proc->pid);
}

void process64_destroy(process64_t* proc) {
    if (!proc || proc->pid == 0) return;

    /* Close any lingering open descriptors and sockets */
    for (int i = 3; i < MAX_FD_PER_PROCESS; i++) {
        if (proc->fds[i].used) {
            if (proc->fds[i].is_socket) {
                socket64_close(proc->fds[i].socket_id);
            } else if (proc->fds[i].vfs_fd >= 0) {
                vfs64_close(proc->fds[i].vfs_fd);
            }
            proc->fds[i].used = false;
            proc->fds[i].vfs_fd = -1;
            proc->fds[i].is_socket = false;
            proc->fds[i].socket_id = -1;
        }
    }
    socket64_close_all_for_pid(proc->pid);

    /* Free private address space */
    if (proc->cr3 && proc->cr3 != vmm64_get_pml4()) {
        if (read_cr3() == proc->cr3) {
            vmm64_switch_pml4(vmm64_get_pml4());
        }
        vmm64_destroy_pml4((uint64_t*)proc->cr3);
        proc->cr3 = 0;
    }

    /* Free 16 KiB kernel stack (4 physical frames) */
    if (proc->kernel_stack_base) {
        for (int i = 0; i < 4; i++) {
            pmm64_free_frame(proc->kernel_stack_base + (i * 4096));
        }
        proc->kernel_stack_base = 0;
        proc->kernel_stack_top = 0;
    }

    proc->state = PROCESS_STATE_UNUSED;
    memset(proc, 0, sizeof(process64_t));
}

int process64_setuid(uint32_t uid) {
    process64_t* cur = process64_get_current();
    if (!cur) return -1;
    if (cur->uid != 0 && uid != cur->uid) return -1;
    cur->uid = uid;
    return 0;
}

uint32_t process64_getuid(void) {
    process64_t* cur = process64_get_current();
    return cur ? cur->uid : 0;
}
