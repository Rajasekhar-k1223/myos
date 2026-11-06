#ifndef ELSEA_X86_64_RING3_H
#define ELSEA_X86_64_RING3_H

#include <stdint.h>

/*
 * Switch to Ring 3 (User Mode) via IRETQ.
 * rip: Entry point in user space
 * rsp: Top of user stack
 * cr3: Page table root (PML4 physical address)
 * arg: Optional argument passed to user process in RDI
 */
void ring3_enter64(uint64_t rip, uint64_t rsp, uint64_t cr3, uint64_t arg);

#endif /* ELSEA_X86_64_RING3_H */

