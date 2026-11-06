#ifndef ELSEA_X86_64_PIT64_H
#define ELSEA_X86_64_PIT64_H

#include <stdint.h>

void pit64_init(uint32_t hz);
uint64_t pit64_get_ticks(void);
uint64_t pit64_get_seconds(void);

#endif /* ELSEA_X86_64_PIT64_H */

