#ifndef ELSEA_X86_64_SCHEDULER64_H
#define ELSEA_X86_64_SCHEDULER64_H

#include <stdint.h>
#include <stdbool.h>
#include "../interrupts/idt64.h"
#include "process64.h"

#define TIME_SLICE_TICKS 2 /* 20 ms at 100 Hz */

void scheduler64_init(void);
void scheduler64_enable(bool en);
bool scheduler64_is_enabled(void);
void scheduler64_tick(registers64_t* regs);
void scheduler64_switch(registers64_t* regs);
void scheduler64_yield(registers64_t* regs);
void scheduler64_sleep(registers64_t* regs, uint32_t ticks);
uint64_t scheduler64_get_ticks(void);
uint64_t scheduler64_get_uptime_ms(void);

#endif /* ELSEA_X86_64_SCHEDULER64_H */

