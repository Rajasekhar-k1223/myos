#ifndef ELSEA_X86_64_APIC_TIMER64_H
#define ELSEA_X86_64_APIC_TIMER64_H

#include <stdint.h>
#include <stdbool.h>
#include "idt64.h"

typedef struct {
    bool        calibrated;
    bool        active;
    uint64_t    timer_frequency_hz;
    uint32_t    ticks_per_100hz;
    const char* calib_source;
    uint64_t    total_ticks;
} apic_timer64_status_t;

int  apic_timer64_init(void);
bool apic_timer64_is_active(void);
const apic_timer64_status_t* apic_timer64_get_status(void);
void apic_timer64_handler(registers64_t* regs);
void apic_timer64_test(void);

#endif /* ELSEA_X86_64_APIC_TIMER64_H */

