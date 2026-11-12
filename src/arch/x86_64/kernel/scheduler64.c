#include "scheduler64.h"
#include "../cpu/cpu64.h"
#include "../cpu/gdt64.h"
#include "../drivers/serial64.h"
#include "../drivers/usb/hid/hid64.h"
#include "../interrupts/idt64.h"
#include "deferred_work64.h"
#include "../net/net_device.h"
#include "../net/arp64.h"
#include <string.h>

static volatile uint64_t g_uptime_ticks = 0;
static volatile int g_time_slice_remaining = TIME_SLICE_TICKS;
static bool g_scheduler_enabled = false;

void scheduler64_init(void) {
    g_uptime_ticks = 0;
    g_time_slice_remaining = TIME_SLICE_TICKS;
    g_scheduler_enabled = false;
    serial64_printf("[SCHED64] Preemptive Round-Robin Scheduler initialized (Quantum: %d ms)\n",
                    TIME_SLICE_TICKS * 10);
}

void scheduler64_enable(bool en) {
    g_scheduler_enabled = en;
    serial64_printf("[SCHED64] Preemption %s\n", en ? "ENABLED" : "DISABLED");
}

bool scheduler64_is_enabled(void) {
    return g_scheduler_enabled;
}

uint64_t scheduler64_get_ticks(void) {
    return g_uptime_ticks;
}

uint64_t scheduler64_get_uptime_ms(void) {
    return g_uptime_ticks * 10; /* 100 Hz = 10 ms per tick */
}

void scheduler64_switch(registers64_t* regs) {
    process64_t* current = process64_get_current();
    if (!current) return;

    /* Find current process index */
    int curr_idx = 0;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (process64_get_by_index(i) == current) {
            curr_idx = i;
            break;
        }
    }

    /* Look for next READY process */
    process64_t* next = NULL;
    for (int i = 1; i <= MAX_PROCESSES; i++) {
        int idx = (curr_idx + i) % MAX_PROCESSES;
        process64_t* p = process64_get_by_index(idx);
        if (p && p->state == PROCESS_STATE_READY) {
            next = p;
            break;
        }
    }

    /* If no ready process found, keep running current if it's still running */
    if (!next) {
        if (current->state == PROCESS_STATE_RUNNING) {
            g_time_slice_remaining = TIME_SLICE_TICKS;
            return;
        }
        /* If current cannot run, pick kernel_idle (PID 0) */
        next = process64_get(0);
        if (!next) return;
    }

    /* If next is current, just reset slice */
    if (next == current) {
        g_time_slice_remaining = TIME_SLICE_TICKS;
        return;
    }

    /* Save current state if running */
    if (current->state == PROCESS_STATE_RUNNING) {
        current->state = PROCESS_STATE_READY;
    }
    if (regs) {
        current->context = *regs;
    }

    /* Context switch to next */
    next->state = PROCESS_STATE_RUNNING;
    process64_set_current(next);
    g_time_slice_remaining = TIME_SLICE_TICKS;

    /* Switch CR3 page table */
    if (next->cr3 && next->cr3 != read_cr3()) {
        write_cr3(next->cr3);
    }

    /* Restore registers into interrupt stack frame */
    if (regs) {
        *regs = next->context;
    }
}

void scheduler64_tick(registers64_t* regs) {
    g_uptime_ticks++;

    /* Poll USB HID events on timer tick */
    hid64_poll();

    /* Process bounded bottom-half deferred work */
    deferred_work_poll(8);

    /* Poll network device */
    net_device_t* default_net = net_device_get_default();
    if (default_net && default_net->ops.poll_rx) {
        default_net->ops.poll_rx(default_net);
    }

    /* Periodic ARP cache cleanup (every 1 second = 100 ticks) */
    if ((g_uptime_ticks % 100) == 0) {
        arp64_periodic();
    }

    /* Send EOI to active interrupt controller (APIC or PIC) */
    interrupt_send_eoi((uint8_t)regs->int_no);

    /* Update sleeping processes */
    for (int i = 0; i < MAX_PROCESSES; i++) {
        process64_t* p = process64_get_by_index(i);
        if (p && p->state == PROCESS_STATE_BLOCKED && p->sleep_ticks > 0) {
            p->sleep_ticks--;
            if (p->sleep_ticks == 0) {
                p->state = PROCESS_STATE_READY;
            }
        }
    }

    process64_t* current = process64_get_current();
    if (current) {
        current->cpu_ticks++;
    }

    if (!g_scheduler_enabled) return;

    if (--g_time_slice_remaining <= 0) {
        scheduler64_switch(regs);
    }
}

void scheduler64_yield(registers64_t* regs) {
    g_time_slice_remaining = 0;
    scheduler64_switch(regs);
}

void scheduler64_sleep(registers64_t* regs, uint32_t ticks) {
    process64_t* current = process64_get_current();
    if (!current) return;

    current->state = PROCESS_STATE_BLOCKED;
    current->sleep_ticks = ticks;
    scheduler64_switch(regs);
}

