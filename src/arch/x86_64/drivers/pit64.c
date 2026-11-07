#include "pit64.h"
#include "../cpu/cpu64.h"
#include "../interrupts/apic_timer64.h"
#include "serial64.h"

#define PIT_CHANNEL0  0x40
#define PIT_CMD       0x43
#define PIT_BASE_FREQ 1193182

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1

static volatile uint64_t g_pit_ticks = 0;
static uint32_t g_pit_hz = 100;

void pit64_init(uint32_t hz) {
    if (apic_timer64_is_active()) {
        serial64_print("[PIT64] Local APIC timer active; skipping legacy 8254 PIT initialization.\n");
        return;
    }

    g_pit_hz = hz;
    g_pit_ticks = 0;

    /* Remap legacy 8259 PIC to IRQ 32-47 */
    outb(PIC1_CMD,  0x11); io_wait();
    outb(PIC2_CMD,  0x11); io_wait();
    outb(PIC1_DATA, 0x20); io_wait(); /* Master base: 32 (0x20) */
    outb(PIC2_DATA, 0x28); io_wait(); /* Slave base:  40 (0x28) */
    outb(PIC1_DATA, 0x04); io_wait(); /* Tell Master that Slave is at IRQ2 */
    outb(PIC2_DATA, 0x02); io_wait(); /* Tell Slave its cascade identity */
    outb(PIC1_DATA, 0x01); io_wait(); /* 8086 mode */
    outb(PIC2_DATA, 0x01); io_wait();

    /* Unmask IRQ 0 (timer) on master PIC, mask all others for now */
    outb(PIC1_DATA, 0xFE); io_wait();
    outb(PIC2_DATA, 0xFF); io_wait();

    /* Configure PIT Channel 0 for square wave mode at given hz */
    uint32_t divisor = PIT_BASE_FREQ / hz;
    outb(PIT_CMD, 0x36);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFF));

    serial64_printf("[PIT64] Initialized 8259 PIC & PIT at %d Hz (Divisor %d)\n", hz, divisor);
}

uint64_t pit64_get_ticks(void) {
    return g_pit_ticks;
}

uint64_t pit64_get_seconds(void) {
    return g_pit_ticks / (g_pit_hz ? g_pit_hz : 100);
}

