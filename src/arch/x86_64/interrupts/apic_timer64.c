#include "apic_timer64.h"
#include "apic64.h"
#include "../cpu/cpu64.h"
#include "../memory/vmm64.h"
#include "../drivers/serial64.h"
#include "../drivers/acpi64.h"
#include "../kernel/scheduler64.h"
#include <string.h>

static apic_timer64_status_t s_timer_status;

bool apic_timer64_is_active(void) {
    return s_timer_status.active;
}

const apic_timer64_status_t* apic_timer64_get_status(void) {
    return &s_timer_status;
}

void apic_timer64_handler(registers64_t* regs) {
    s_timer_status.total_ticks++;
    scheduler64_tick(regs);
}

static bool calibrate_with_hpet(void) {
    const acpi64_hpet_info_t* hpet_info = acpi64_get_hpet_info();
    if (!hpet_info || !hpet_info->present || hpet_info->address.address == 0) {
        return false;
    }

    uint64_t hpet_phys = hpet_info->address.address;
    uint64_t hpet_virt = 0;
    int map_res = vmm64_map_mmio(hpet_phys, 1024, VMM_MMIO_FLAG_UNCACHEABLE, &hpet_virt);
    if (map_res != 0 || hpet_virt == 0) {
        return false;
    }

    uint32_t clk_period_fs = *(volatile uint32_t*)(hpet_virt + 0x04);
    if (clk_period_fs == 0 || clk_period_fs > 100000000) {
        vmm64_unmap_mmio(hpet_virt, 1024);
        return false;
    }

    /* Enable main counter (Bit 0 of General Config Register at 0x10) */
    *(volatile uint64_t*)(hpet_virt + 0x10) |= 1ULL;

    /* Calculate HPET ticks for 10 milliseconds (10^13 femtoseconds) */
    uint64_t target_ticks = 10000000000000ULL / clk_period_fs;

    /* Set APIC Timer divisor to 16 */
    apic64_write(APIC_REG_TIMER_DIV, 0x03);

    /* Mask APIC Timer LVT during calibration */
    apic64_write(APIC_REG_LVT_TIMER, 0x10000);

    /* Set APIC initial count to max */
    apic64_write(APIC_REG_TIMER_INITCNT, 0xFFFFFFFF);

    /* Measure 10 ms interval via HPET main counter at offset 0xF0 */
    uint64_t start_hpet = *(volatile uint64_t*)(hpet_virt + 0xF0);
    while ((*(volatile uint64_t*)(hpet_virt + 0xF0) - start_hpet) < target_ticks);

    uint32_t remaining = apic64_read(APIC_REG_TIMER_CURRCNT);
    apic64_write(APIC_REG_LVT_TIMER, 0x10000); /* Stop timer */

    uint32_t elapsed = 0xFFFFFFFF - remaining;
    if (elapsed < 100) {
        vmm64_unmap_mmio(hpet_virt, 1024);
        return false;
    }

    s_timer_status.ticks_per_100hz = elapsed;
    s_timer_status.timer_frequency_hz = (uint64_t)elapsed * 100ULL * 16ULL;
    s_timer_status.calib_source = "HPET (10 ms reference)";
    s_timer_status.calibrated = true;

    vmm64_unmap_mmio(hpet_virt, 1024);
    return true;
}

static bool calibrate_with_pit(void) {
    uint8_t orig_61 = inb(0x61);

    /* Gate low */
    outb(0x61, (orig_61 & ~0x02) & ~0x01);

    /* Channel 2, lobyte/hibyte, mode 0 (interrupt on terminal count), binary */
    outb(0x43, 0xB0);

    /* 11932 ticks at 1.193182 MHz is ~10.000 ms */
    outb(0x42, (uint8_t)(11932 & 0xFF));
    outb(0x42, (uint8_t)((11932 >> 8) & 0xFF));

    /* Set APIC Timer divisor to 16 */
    apic64_write(APIC_REG_TIMER_DIV, 0x03);

    /* Mask APIC Timer LVT during calibration */
    apic64_write(APIC_REG_LVT_TIMER, 0x10000);

    /* Set initial count to max */
    apic64_write(APIC_REG_TIMER_INITCNT, 0xFFFFFFFF);

    /* Gate high to start PIT counting */
    outb(0x61, (orig_61 & ~0x02) | 0x01);

    /* Wait for Channel 2 output (Bit 5 of port 0x61) to go high */
    while ((inb(0x61) & 0x20) == 0);

    uint32_t remaining = apic64_read(APIC_REG_TIMER_CURRCNT);
    apic64_write(APIC_REG_LVT_TIMER, 0x10000);

    /* Restore port 0x61 */
    outb(0x61, orig_61);

    uint32_t elapsed = 0xFFFFFFFF - remaining;
    if (elapsed < 100) {
        return false;
    }

    s_timer_status.ticks_per_100hz = elapsed;
    s_timer_status.timer_frequency_hz = (uint64_t)elapsed * 100ULL * 16ULL;
    s_timer_status.calib_source = "PIT Channel 2 (10 ms reference)";
    s_timer_status.calibrated = true;
    return true;
}

int apic_timer64_init(void) {
    memset(&s_timer_status, 0, sizeof(s_timer_status));

    if (!apic64_is_active()) {
        serial64_print("[APIC_TIMER] ERROR: Local APIC is not active!\n");
        return -1;
    }

    /* 1. Attempt calibration via HPET, fallback to PIT */
    bool ok = calibrate_with_hpet();
    if (!ok) {
        serial64_print("[APIC_TIMER] HPET calibration unavailable; falling back to PIT Channel 2...\n");
        ok = calibrate_with_pit();
    }

    if (!ok) {
        serial64_print("[APIC_TIMER] ERROR: Timer calibration failed on all sources!\n");
        return -2;
    }

    serial64_printf("[APIC_TIMER] Calibration successful via %s: %d ticks/10ms, Bus Freq: %d MHz\n",
                    s_timer_status.calib_source,
                    s_timer_status.ticks_per_100hz,
                    (uint32_t)(s_timer_status.timer_frequency_hz / 1000000ULL));

    /* 2. Configure Local APIC Timer for Periodic Mode at 100 Hz */
    /* Set divisor to 16 */
    apic64_write(APIC_REG_TIMER_DIV, 0x03);

    /* Bit 17 = 1 (Periodic), Bit 16 = 0 (Unmasked), Vector = APIC_TIMER_VECTOR (0x40) */
    uint32_t lvt_val = 0x20000 | APIC_TIMER_VECTOR;
    apic64_write(APIC_REG_LVT_TIMER, lvt_val);

    /* Set Initial Count to calibrated 10 ms count */
    apic64_write(APIC_REG_TIMER_INITCNT, s_timer_status.ticks_per_100hz);

    s_timer_status.active = true;

    serial64_printf("[APIC_TIMER] Local APIC Timer online: 100 Hz periodic tick on Vector 0x%x\n",
                    APIC_TIMER_VECTOR);

    return 0;
}

void apic_timer64_test(void) {
    serial64_print("[TEST-TIMER] Running Local APIC Timer Verification...\n");

    if (s_timer_status.calibrated && s_timer_status.ticks_per_100hz > 0) {
        serial64_printf("[TEST-TIMER 1] PASS: Calibrated via %s (Ticks: %d, Freq: %d MHz)\n",
                        s_timer_status.calib_source,
                        s_timer_status.ticks_per_100hz,
                        (uint32_t)(s_timer_status.timer_frequency_hz / 1000000ULL));
    } else {
        serial64_print("[TEST-TIMER 1] FAIL: Timer not calibrated\n");
    }

    uint32_t lvt = apic64_read(APIC_REG_LVT_TIMER);
    if ((lvt & 0x20000) && ((lvt & 0xFF) == APIC_TIMER_VECTOR) && ((lvt & 0x10000) == 0)) {
        serial64_printf("[TEST-TIMER 2] PASS: Periodic mode active on vector 0x%x\n", APIC_TIMER_VECTOR);
    } else {
        serial64_printf("[TEST-TIMER 2] FAIL: LVT Timer mode unexpected (0x%x)\n", lvt);
    }

    serial64_print("[TEST-TIMER] Verification Complete.\n");
}

