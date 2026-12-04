#include "apic.h"
#include "acpi.h"
#include "paging.h"
#include "kernel.h"
#include "pit.h"

#define APIC_ID_REG      0x0020
#define APIC_EOI_REG     0x00B0
#define APIC_SPURIOUS    0x00F0
#define APIC_ICR_LOW     0x0300
#define APIC_ICR_HIGH    0x0310
#define APIC_LVT_TIMER   0x0320
#define APIC_TIMER_INIT  0x0380
#define APIC_TIMER_CUR   0x0390
#define APIC_TIMER_DIV   0x03E0

static inline void apic_write(uint32_t reg, uint32_t val) {
    *((volatile uint32_t*)(local_apic_base + reg)) = val;
}

static inline uint32_t apic_read(uint32_t reg) {
    return *((volatile uint32_t*)(local_apic_base + reg));
}

uint8_t apic_get_id(void) {
    if (!local_apic_base) return bsp_apic_id;
    return (uint8_t)(apic_read(APIC_ID_REG) >> 24);
}

void apic_init(void) {
    if (!local_apic_base) return;
    
    // Enable APIC and set spurious interrupt vector to 0xFF
    apic_write(APIC_SPURIOUS, 0x1FF); // bit 8 sets APIC enabled

    // Program LINT0 to ExtINT mode to let PIC interrupts pass through!
    // LINT0 is at APIC_LVT_LINT0 (0x350).
    // Bits: Vector (0..7), Delivery Mode (8..10) = 111 (ExtINT), Mask (16) = 0
    apic_write(0x350, 0x0700); // Delivery Mode = ExtINT, Unmasked
    
    static int bsp_initialized = 0;
    if (!bsp_initialized) {
        bsp_apic_id = apic_get_id();
        bsp_initialized = 1;
        terminal_printf("[APIC] BSP ID is %d\n", bsp_apic_id);
    }
}

void apic_send_init(uint8_t apic_id) {
    apic_write(APIC_ICR_HIGH, (uint32_t)apic_id << 24);
    apic_write(APIC_ICR_LOW, 0x00004500); // INIT, Level=Assert, Trigger=Level
    // Wait for delivery to complete
    uint32_t timeout = pit_get_ticks() + 10;
    while ((apic_read(APIC_ICR_LOW) & (1 << 12)) && pit_get_ticks() < timeout) {
        // Spin until delivery status bit clears
    }
    // Note: Do NOT send INIT De-assert — it's a broadcast to ALL CPUs (including BSP)
    // and would reset the BSP too. Modern (P6+) systems don't require it.
}

void apic_send_sipi(uint8_t apic_id, uint8_t vector) {
    apic_write(APIC_ICR_HIGH, (uint32_t)apic_id << 24);
    apic_write(APIC_ICR_LOW, 0x00004600 | vector); // Start-Up (SIPI)
    
    uint32_t timeout = pit_get_ticks() + 10;
    while ((apic_read(APIC_ICR_LOW) & (1 << 12)) && pit_get_ticks() < timeout);
}

void apic_eoi(void) {
    apic_write(APIC_EOI_REG, 0);
}

/* TLB shootdowns are serialized so the shared acknowledgement counter
 * cannot mix acknowledgements from concurrent requests. */
static volatile uint32_t tlb_shootdown_lock;
static volatile uint32_t tlb_shootdown_acks;
extern volatile int ap_count;

/* Called by the vector 0x3E handler after its local CR3 reload. */
void apic_tlb_shootdown_ack(void) {
    __sync_fetch_and_add(&tlb_shootdown_acks, 1u);
}

/* Send TLB-shootdown IPI to every other online core. Return failure rather
 * than silently allowing callers to reuse memory without remote invalidation. */
int apic_send_tlb_shootdown(void) {
    uint32_t flags;
    asm volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    while (__sync_lock_test_and_set(&tlb_shootdown_lock, 1u)) {
        /* A concurrent shootdown may be waiting for this CPU's IPI ACK.
         * Temporarily accept interrupts while contending for the lock. */
        asm volatile("sti" ::: "memory");
        while (tlb_shootdown_lock) asm volatile("pause");
        asm volatile("cli" ::: "memory");
    }

    int expected = ap_count;
    if (expected < 0) expected = 0;
    if (!local_apic_base) {
        __sync_lock_release(&tlb_shootdown_lock);
        if (flags & (1u << 9)) asm volatile("sti" ::: "memory");
        return expected == 0;
    }

    if (expected == 0) {
        __sync_lock_release(&tlb_shootdown_lock);
        if (flags & (1u << 9)) asm volatile("sti" ::: "memory");
        return 1;
    }

    tlb_shootdown_acks = 0;
    apic_write(APIC_ICR_HIGH, 0);
    apic_write(APIC_ICR_LOW, (3u << 18) | 0x00004000 | 0x3E);

    /* Bound both ICR delivery and remote-handler acknowledgement waits. */
    uint32_t budget = 100000000u;
    while ((apic_read(APIC_ICR_LOW) & (1u << 12)) && budget--)
        asm volatile("pause");

    int delivered = !(apic_read(APIC_ICR_LOW) & (1u << 12));
    budget = 100000000u;
    while (delivered && tlb_shootdown_acks < (uint32_t)expected && budget--)
        asm volatile("pause");

    int complete = delivered &&
                   tlb_shootdown_acks >= (uint32_t)expected;
    __sync_lock_release(&tlb_shootdown_lock);
    if (flags & (1u << 9)) asm volatile("sti" ::: "memory");
    return complete;
}

void apic_timer_init(void) {
    if (!local_apic_base) return;

    // Divide by 16
    apic_write(APIC_TIMER_DIV, 0x03);

    // Set periodic mode (bit 17) and map to vector 48
    apic_write(APIC_LVT_TIMER, 48 | 0x20000);

    // Set initial count
    apic_write(APIC_TIMER_INIT, 100000); // Tweak this value for ~1ms or 10ms
}
