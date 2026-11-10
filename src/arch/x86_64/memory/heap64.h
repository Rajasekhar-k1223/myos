#ifndef ELSEA_ARCH_X86_64_HEAP64_H
#define ELSEA_ARCH_X86_64_HEAP64_H

#include "shared/types64.h"

void  heap64_init(void);
void* kmalloc64(size_t size);
void* kzalloc64(size_t size);
void  kfree64(void* ptr);
void  heap64_dump_stats(void);
void  heap64_test_concurrency(void);

#endif /* ELSEA_ARCH_X86_64_HEAP64_H */

