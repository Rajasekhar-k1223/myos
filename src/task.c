#include "task.h"
#include "pit.h"
#include "string.h"
#include "kernel.h"
#include "paging.h"
#include <stdint.h>

#include "apic.h"
#include "acpi.h"

/* Keep the C context layout synchronized with context_switch.S offsets. */
_Static_assert(sizeof(cpu_context_t) == 40u, "cpu_context_t assembly size mismatch");
_Static_assert(offsetof(cpu_context_t, esp) == 12u, "cpu_context_t ESP offset mismatch");
_Static_assert(offsetof(cpu_context_t, eflags) == 36u, "cpu_context_t EFLAGS offset mismatch");

/* ── Globals ─────────────────────────────────────────────────────────────── */
task_t tasks[MAX_TASKS]; /* non-static: shell ps command reads it directly */
static int     current_tasks[256];
// Note: initialized to -1 in tasking_init(), NOT via static init
// (BSS zero-init would give 0 = task[0], causing APs to corrupt BSP task)
static int     task_count_n = 0;
static uint32_t scheduler_lock = 0;
static uint32_t scheduler_irq_flags[256];
#define COMPLETED_PID_HISTORY 256
typedef struct {
    uint32_t pid;
    uint32_t parent_pid;
} completed_child_t;
static completed_child_t completed_pids[COMPLETED_PID_HISTORY];
static uint32_t completed_pid_cursor;

static inline void lock_sched(void) {
    uint32_t flags;
    asm volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    while (__sync_lock_test_and_set(&scheduler_lock, 1u)) {
        while (scheduler_lock) asm volatile("pause");
    }
    scheduler_irq_flags[apic_get_id()] = flags;
}

static inline void unlock_sched(void) {
    uint32_t flags = scheduler_irq_flags[apic_get_id()];
    __sync_lock_release(&scheduler_lock);
    if (flags & (1u << 9))
        asm volatile("sti" ::: "memory");
}

/* Scheduler handoff releases the lock but keeps local interrupts disabled
 * until context_switch has saved the old stack and installed the new one. */
static inline uint32_t unlock_sched_deferred(void) {
    uint32_t flags = scheduler_irq_flags[apic_get_id()];
    __sync_lock_release(&scheduler_lock);
    return flags;
}

extern void context_switch(cpu_context_t* old_ctx, cpu_context_t* new_ctx,
                           int* old_cpu, uint32_t old_eflags);
extern uint32_t* paging_get_current_dir();
extern uint32_t* kernel_page_directory;
extern void paging_switch_directory(uint32_t* dir);
extern void tss_set_stack(uint32_t core_idx, uint32_t ss0, uint32_t esp0);
void jump_usermode(void);

/* ── Helpers ─────────────────────────────────────────────────────────────── */
static uint32_t next_id = 0;

static task_t* alloc_slot(void) {
    for (int i = 0; i < MAX_TASKS; i++)
        if (tasks[i].state == TASK_DEAD) return &tasks[i];
    return 0;
}

/* Reap only after a task has stopped executing on every CPU. The scheduler
 * changes current_tasks[] and CR3 while holding scheduler_lock, so the scan
 * below cannot observe the middle of a context switch. Destruction happens
 * outside the scheduler lock because PMM/paging operations may take locks. */
static void reap_zombie_tasks(void) {
    for (;;) {
        int victim = -1;
        uint32_t* directory = 0;

        lock_sched();
        for (int i = 0; i < MAX_TASKS; ++i) {
            if (tasks[i].state != TASK_ZOMBIE || tasks[i].cpu != -1)
                continue;

            int active = 0;
            for (int cpu = 0; cpu < 256; ++cpu) {
                if (current_tasks[cpu] == i) {
                    active = 1;
                    break;
                }
            }
            if (active) continue;

            tasks[i].state = TASK_REAPING;
            directory = tasks[i].page_directory;
            victim = i;
            break;
        }
        unlock_sched();

        if (victim < 0) return;

        /* Kernel threads share the kernel directory; only cloned user
         * address spaces own private page tables and user frames. */
        int cleanup_ok = 1;
        if (directory && directory != kernel_page_directory)
            cleanup_ok = paging_destroy_directory(directory);

        lock_sched();
        if (tasks[victim].state == TASK_REAPING) {
            if (cleanup_ok) {
                tasks[victim].page_directory = 0;
                tasks[victim].state = TASK_DEAD;
                tasks[victim].cpu = -1;
            } else {
                /* Never recycle a task slot while its private address space
                 * may still own frames. Leave it zombie for diagnosis/retry. */
                tasks[victim].state = TASK_ZOMBIE;
            }
        }
        unlock_sched();
        if (!cleanup_ok) return;
    }
}

/* ── Public API ──────────────────────────────────────────────────────────── */

task_t* task_current(void) {
    int idx = current_tasks[apic_get_id()];
    if (idx < 0 || idx >= MAX_TASKS) return &tasks[0];
    return &tasks[idx];
}

const char* task_current_name(void) {
    task_t* t = task_current();
    return t ? t->name : "(none)";
}

uint32_t task_getpid(void) {
    int idx = current_tasks[apic_get_id()];
    if (idx < 0 || idx >= MAX_TASKS) return 0;
    return tasks[idx].id;
}

uint32_t task_count(void) {
    uint32_t n = 0;
    lock_sched();
    for (int i = 0; i < MAX_TASKS; i++)
        if (tasks[i].state != TASK_DEAD &&
            tasks[i].state != TASK_ZOMBIE &&
            tasks[i].state != TASK_REAPING) n++;
    unlock_sched();
    return n;
}

/*
 * Initialise the tasking subsystem.
 * The currently-running code becomes task 0 ("kernel").
 */
void tasking_init(void) {
    memset(tasks, 0, sizeof(tasks));
    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].state = TASK_DEAD;
        tasks[i].cpu = -1;
        tasks[i].affinity = -1;
    }
    for (int i = 0; i < 256; i++) {
        current_tasks[i] = -1;
    }

    /* Adopt the current execution context as task 0 */
    tasks[0].id    = next_id++;
    tasks[0].state = TASK_RUNNING;
    tasks[0].cpu   = bsp_apic_id;
    tasks[0].affinity = bsp_apic_id; // Kernel task MUST run on BSP for now
    strncpy(tasks[0].name, "kernel", TASK_NAME_LEN - 1);
    tasks[0].page_directory = paging_get_current_dir();
    tasks[0].kernel_stack = (uint32_t)(tasks[0].stack + TASK_STACK_SIZE);
    task_count_n = 1;
    for (int i = 0; i < COMPLETED_PID_HISTORY; ++i) {
        completed_pids[i].pid = 0xFFFFFFFFu;
        completed_pids[i].parent_pid = 0xFFFFFFFFu;
    }
    completed_pid_cursor = 0;
    
    current_tasks[bsp_apic_id]  = 0;
}

/* Called by each AP core before enabling interrupts.
 * Marks the AP as having no current task so the first scheduler tick
 * correctly picks a READY task instead of inheriting task[0]. */
void tasking_init_ap(void) {
    uint8_t id = apic_get_id();
    current_tasks[id] = -1;
}

static void idle_thread(void) {
    while (1) {
        asm volatile("sti; hlt");
    }
}

void task_create_idle(uint8_t core_id) {
    int tid = task_create("idle", idle_thread);
    if (tid >= 0) {
        lock_sched();
        /* task_create returns a PID, not a TCB array index. */
        for (int i = 0; i < MAX_TASKS; ++i) {
            if (tasks[i].id == (uint32_t)tid &&
                tasks[i].state != TASK_DEAD) {
                tasks[i].affinity = core_id;
                break;
            }
        }
        unlock_sched();
    }
}

/*
 * Create a new kernel thread starting at entry().
 * Sets up a minimal stack frame so the first context_switch lands in entry().
 */
int task_create(const char* name, void (*entry)(void)) {
    lock_sched();
    task_t* t = alloc_slot();
    if (!t) {
        unlock_sched();
        return -1;
    }

    memset(t, 0, sizeof(task_t));
    t->id    = next_id++;
    t->parent_id = task_getpid();
    t->state = TASK_READY;
    t->cpu   = -1;
    t->affinity = -1; /* kernel threads may run on any online CPU */
    strncpy(t->name, name, TASK_NAME_LEN - 1);

    /*
     * context_switch.S restore path:
     *   1. Restores edi/esi/ebp/ebx/edx from ctx struct fields (NOT from stack)
     *   2. Restores eflags from ctx.eflags
     *   3. mov ctx.esp -> %esp      (restores stack pointer)
     *   4. ret                      (pops EIP from [esp])
     *
     * For a new task, ctx.esp must point to the entry address on the stack,
     * so that `ret` pops entry and jumps there.
     * task_exit sits above entry so that if entry() does `ret`, it lands there.
     */
    uint32_t* sp = (uint32_t*)(t->stack + TASK_STACK_SIZE);
    *(--sp) = (uint32_t)task_exit;   /* if entry() returns — popped by entry's ret */
    *(--sp) = (uint32_t)entry;       /* popped by context_switch's final ret       */

    t->page_directory = paging_get_current_dir();
    t->kernel_stack   = (uint32_t)(t->stack + TASK_STACK_SIZE);

    t->ctx.esp    = (uint32_t)sp;     /* points to entry — ret pops it as EIP      */
    t->ctx.eip    = (uint32_t)entry;  /* informational; not used by context_switch  */
    t->ctx.eflags = 0x202;            /* IF=1, reserved bit 1 always set            */
    /* edi/esi/ebp/ebx/edx/eax = 0 from memset — restored from ctx by context_switch */

    task_count_n++;
    int created_id = (int)t->id;
    unlock_sched();
    return created_id;
}

/*
 * Create a new Ring 3 User Mode task.
 */
int task_create_user_with_tls(const char* name, uint32_t entry,
                             uint32_t user_stack_top, uint32_t* page_directory,
                             uint32_t tls_base) {
    if (!page_directory) return -1;
    lock_sched();
    task_t* t = alloc_slot();
    if (!t) {
        unlock_sched();
        return -1;
    }

    memset(t, 0, sizeof(task_t));
    t->id    = next_id++;
    t->parent_id = task_getpid();
    t->state = TASK_READY;
    t->cpu   = -1;
    strncpy(t->name, name, TASK_NAME_LEN - 1);

    t->page_directory = page_directory;
    t->tls_base = tls_base;
    t->mmap_next = 0x40000000;
    t->brk       = 0x50000000;
    uint32_t* sp = (uint32_t*)(t->stack + TASK_STACK_SIZE);
    t->kernel_stack = (uint32_t)sp;

    // Set up an IRET frame for User Mode
    *(--sp) = 0x23;             // SS (User Data Segment)
    *(--sp) = user_stack_top;   // User ESP
    *(--sp) = 0x202;            // EFLAGS (IF=1)
    *(--sp) = 0x1B;             // CS (User Code Segment)
    *(--sp) = entry;            // EIP (User entry point)
    
    // Note: context_switch uses 'ret' to jump to the new task,
    // so we MUST push the entry point (jump_usermode) onto the stack!
    extern void jump_usermode(void);
    *(--sp) = (uint32_t)jump_usermode;

    t->ctx.esp    = (uint32_t)sp;
    t->ctx.eip    = (uint32_t)jump_usermode; // Not strictly needed anymore, but keep for debug
    t->ctx.eflags = 0x202;

    t->affinity  = -1; /* allow scheduler to run on any AP core */
    task_count_n++;
    int created_id = (int)t->id;
    unlock_sched();
    return created_id;
}


int task_create_user(const char* name, uint32_t entry,
                     uint32_t user_stack_top, uint32_t* page_directory) {
    return task_create_user_with_tls(name, entry, user_stack_top,
                                     page_directory, 0);
}

extern void clone_context(cpu_context_t* ctx);

int task_fork(struct registers* regs) {
    if (!regs) return -1;
    /* Keep this CPU on the parent while cloning, but do not hold the global
     * scheduler lock across the cross-CPU TLB shootdown. Other CPUs must remain
     * able to take vector 0x3E and acknowledge the invalidation. */
    uint32_t irq_flags;
    asm volatile("pushfl; popl %0; cli" : "=r"(irq_flags) :: "memory");

    task_t* parent = task_current();
    uint32_t* child_directory = paging_clone_directory();
    if (!child_directory) {
        if (irq_flags & (1u << 9)) asm volatile("sti" ::: "memory");
        return -1;
    }

    lock_sched();
    parent = task_current();
    task_t* child = alloc_slot();
    if (!child) {
        unlock_sched();
        (void)paging_destroy_directory(child_directory);
        if (irq_flags & (1u << 9)) asm volatile("sti" ::: "memory");
        return -1;
    }
    memcpy(child, parent, sizeof(task_t));

    /* Reset signal state: child must not inherit parent's pending signals */
    child->pending_signals    = 0;
    child->in_signal_handler = 0;

    child->id = next_id++;
    child->parent_id = parent->id;
    child->state = TASK_READY;
    child->cpu = -1;
    child->affinity = parent->affinity;
    child->page_directory = child_directory;

    uint32_t offset = (uint32_t)child->stack - (uint32_t)parent->stack;
    child->kernel_stack += offset;

    clone_context(&child->ctx);

    if (task_current() == parent) {
        child->ctx.esp += offset;
        child->ctx.ebp += offset; /* Assuming EBP is on the stack */

        /* Fix the EBP chain on the child's stack so it does not point at the
         * parent's stack. */
        uint32_t* child_ebp = (uint32_t*)child->ctx.ebp;
        uint32_t child_stack_bottom = (uint32_t)child->stack;
        uint32_t child_stack_top = child_stack_bottom + TASK_STACK_SIZE;
        while ((uint32_t)child_ebp >= child_stack_bottom &&
               (uint32_t)child_ebp < child_stack_top) {
            uint32_t next_ebp = *child_ebp;
            if (next_ebp >= (uint32_t)parent->stack &&
                next_ebp < (uint32_t)parent->stack + TASK_STACK_SIZE) {
                *child_ebp = next_ebp + offset;
                child_ebp = (uint32_t*)*child_ebp;
            } else {
                break;
            }
        }

        struct registers* child_regs =
            (struct registers*)((uint32_t)regs + offset);
        child_regs->eax = 0; /* Return 0 in child. */

        task_count_n++;
        int child_id = (int)child->id;
        unlock_sched();
        if (irq_flags & (1u << 9)) asm volatile("sti" ::: "memory");
        return child_id;
    }

    /* The copied child context resumes here after the parent has released the
     * scheduler lock. The syscall return value in the child is zero. */
    return 0;
}

int task_waitpid(int pid) {
    if (pid < 0) return -1;

    lock_sched();
    int current = current_tasks[apic_get_id()];
    if (current < 0 || current >= MAX_TASKS) {
        unlock_sched();
        return -1;
    }
    uint32_t caller_pid = tasks[current].id;

    /* A process may wait only for its own child. Retain the parent PID in the
     * bounded completion history so reaped children remain waitable without
     * allowing unrelated processes to claim another parent's completion. */
    for (int i = 0; i < COMPLETED_PID_HISTORY; ++i) {
        if (completed_pids[i].pid == (uint32_t)pid &&
            completed_pids[i].parent_pid == caller_pid) {
            unlock_sched();
            return 0;
        }
    }

    int found = 0;
    int already_exited = 0;
    for (int i = 0; i < MAX_TASKS; ++i) {
        if (tasks[i].id == (uint32_t)pid &&
            tasks[i].parent_id == caller_pid &&
            tasks[i].state != TASK_DEAD) {
            found = 1;
            already_exited = (tasks[i].state == TASK_ZOMBIE ||
                              tasks[i].state == TASK_REAPING);
            break;
        }
    }
    if (!found) {
        unlock_sched();
        return -1;
    }
    if (already_exited) {
        unlock_sched();
        return 0;
    }

    /* Keep CPU ownership until schedule() switches away. If the child
     * exits in this small window, it may mark us READY, but another CPU still
     * cannot run this task while cpu remains assigned here. */
    tasks[current].state = TASK_WAITING;
    tasks[current].wait_pid = (uint32_t)pid;
    unlock_sched();

    schedule();
    return 0;
}

/* Called by a task when it wants to stop. */
void task_exit(void) {
    lock_sched();
    uint8_t core_id = apic_get_id();
    int current = current_tasks[core_id];
    if (current < 0 || current >= MAX_TASKS) {
        unlock_sched();
        for (;;) __asm__ volatile("cli; hlt");
    }
    uint32_t my_id = tasks[current].id;
    completed_child_t* completed =
        &completed_pids[completed_pid_cursor++ % COMPLETED_PID_HISTORY];
    completed->pid = my_id;
    completed->parent_pid = tasks[current].parent_id;
    /* Keep the slot unavailable until a different task is running and the
     * old address space/stack can be safely reclaimed. */
    tasks[current].state = TASK_ZOMBIE;
    /* Keep CPU ownership until the assembly switch has left this task's
     * kernel stack; context_switch releases cpu after installing the new ESP. */
    if (task_count_n) task_count_n--;
    
    // Wake up anyone waiting for us
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_WAITING && tasks[i].wait_pid == my_id) {
            tasks[i].state = TASK_READY;
            tasks[i].wait_pid = 0;
        }
    }
    
    unlock_sched();
    schedule(); /* yield — never returns to this task */
    for (;;) __asm__ volatile("hlt");
}

/* Sleep for approximately ms milliseconds (rounded to 10 ms ticks). */
void task_sleep(uint32_t ms) {
    /* Use 64-bit arithmetic so a large millisecond value cannot wrap into a
     * short sleep. Clamp to the largest representable scheduler interval. */
    uint64_t ticks64 = ((uint64_t)ms * 100u) / 1000u;
    if (!ticks64) ticks64 = 1;
    if (ticks64 > 0xFFFFFFFFu) ticks64 = 0xFFFFFFFFu;
    uint32_t ticks = (uint32_t)ticks64;
    lock_sched();
    int current = current_tasks[apic_get_id()];
    if (current >= 0 && current < MAX_TASKS) {
        tasks[current].state = TASK_SLEEPING;
        tasks[current].sleep_ticks = ticks;
    }
    unlock_sched();
    schedule();
}

/*
 * Called from the PIT IRQ0 handler every tick (100 Hz).
 * Decrements sleep counters and wakes tasks whose time has come.
 */
void task_tick(void) {
    lock_sched();
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_SLEEPING) {
            if (tasks[i].sleep_ticks > 0)
                tasks[i].sleep_ticks--;
            if (tasks[i].sleep_ticks == 0)
                tasks[i].state = TASK_READY;
        }
    }
    unlock_sched();
}

/*
 * Round-robin scheduler.
 * Picks the next READY task and switches to it.
 */
void schedule(void) {
    lock_sched();
    int core_id = apic_get_id();
    int old = current_tasks[core_id];

    /* Keep the outgoing task assigned to this CPU until the assembly
     * handoff has saved its context and moved ESP to the incoming stack.
     * This prevents another core from restoring a half-saved context. */
    if (old != -1 && tasks[old].state == TASK_RUNNING)
        tasks[old].state = TASK_READY;

    /* Find next READY task (round-robin) */
    int next = -1;
    int start = (old == -1) ? 0 : old;
    for (int i = 1; i <= MAX_TASKS; i++) {
        int candidate = (start + i) % MAX_TASKS;
        // We can pick it if it's READY and (unassigned to any running cpu) and (has no affinity OR matches our core)
        if (tasks[candidate].state == TASK_READY && tasks[candidate].cpu == -1 &&
            (tasks[candidate].affinity == -1 || tasks[candidate].affinity == core_id)) {
            next = candidate;
            break;
        }
    }

    // If we're already running the chosen task, do nothing
    if (next == old) {
        unlock_sched();
        reap_zombie_tasks();
        return;
    }

    /* No other ready task */
    if (next == -1) {
        if (old != -1 && tasks[old].state == TASK_READY) {
            tasks[old].state = TASK_RUNNING;
            tasks[old].cpu = core_id;
            unlock_sched();
            reap_zombie_tasks();
            return; /* no switch needed */
        }
        
        // If we reach here, we MUST switch to an idle task bound to us.
        for (int i = 0; i < MAX_TASKS; i++) {
            if (tasks[i].state == TASK_READY && tasks[i].cpu == -1 && tasks[i].affinity == core_id) {
                next = i;
                break;
            }
        }
        
        if (next == -1) {
            // No idle task found? This is a fatal error or we are booting.
            if (old == -1) {
                unlock_sched();
                reap_zombie_tasks();
                return; // Nothing to run yet. Return to ap_main's idle loop.
            }
            unlock_sched();
            terminal_printf("\n[FATAL] Core %d has no ready tasks and no idle task!\n", core_id);
            for (;;) asm("cli; hlt");
        }
    }

    current_tasks[core_id] = next;
    tasks[next].cpu = core_id;
    tasks[next].state = TASK_RUNNING;

    // Switch Address Space
    if (tasks[next].page_directory && tasks[next].page_directory != paging_get_current_dir()) {
        paging_switch_directory(tasks[next].page_directory);
    }
    
    tss_set_stack(core_id, 0x10, tasks[next].kernel_stack);

    uint32_t old_eflags = unlock_sched_deferred();

    static cpu_context_t dummy_ctx[MAX_APIC_IDS];
    cpu_context_t* old_ctx = (old != -1) ? &tasks[old].ctx : &dummy_ctx[core_id];
    int* old_cpu = (old != -1) ? &tasks[old].cpu : 0;

    context_switch(old_ctx, &tasks[next].ctx, old_cpu, old_eflags);

    /* This code resumes on a task's own stack after a later context switch;
     * the task that just stopped running is now safe to reap if unreferenced. */
    reap_zombie_tasks();
}

void task_check_signals(struct registers* regs) {
    if ((regs->cs & 0x3) != 3) return; // Only deliver signals when returning to Userspace
    
    task_t* cur = task_current();
    if (!cur || cur->state == TASK_DEAD) return;
    
    if (cur->pending_signals && !cur->in_signal_handler) {
        int sig = -1;
        for (int i=0; i<32; i++) {
            if (cur->pending_signals & (1<<i)) { sig = i; break; }
        }
        if (sig == -1) return;
        
        cur->pending_signals &= ~(1<<sig);
        
        uint32_t handler = cur->sig_handlers[sig];
        if (handler == 0) {
            // Default action (kill)
            task_exit();
        } else {
            // Inject trampoline
            cur->in_signal_handler = 1;
            
            // Build the signal frame on the user stack
            uint32_t* ustack = (uint32_t*)regs->useresp;
            
            // Push values (downwards)
            ustack--; *ustack = regs->useresp; // old ESP
            ustack--; *ustack = regs->eflags;  // old EFLAGS
            ustack--; *ustack = regs->eip;     // old EIP
            
            // Push a fake return address that points to a syscall (sys_sigreturn)
            // But wait, how does the user return? 
            // In Linux, the kernel provides a restorer on the stack or vDSO.
            // We can just push an invalid address or let the user call sigreturn explicitly?
            // Actually, we can push the syscall instruction itself on the stack!
            // int 0x80 is 0x80CD. Let's push a small machine code snippet.
            // ustack is uint32_t, so we can write 0x000080CD (int 0x80; ud2)
            // But NX bit might prevent execution on stack. 
            // The simplest way in ElseaOS: require the user handler to call `sys_sigreturn()`.
            // We will just pass `sig` as the first argument.
            ustack--; *ustack = sig; // Argument 1
            ustack--; *ustack = 0xDEADC0DE; // Fake return address
            
            regs->useresp = (uint32_t)ustack;
            regs->eip = handler;
        }
    }
}
