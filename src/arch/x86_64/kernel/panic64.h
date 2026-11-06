#ifndef ELSEA_X86_64_PANIC64_H
#define ELSEA_X86_64_PANIC64_H

#include <stdint.h>

void kpanic64(const char* message, const char* file, int line);

#define KPANIC(msg) kpanic64(msg, __FILE__, __LINE__)

#endif /* ELSEA_X86_64_PANIC64_H */

