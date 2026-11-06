#ifndef ELSEA_SHARED_TYPES64_H
#define ELSEA_SHARED_TYPES64_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint64_t phys_addr_t;
typedef uint64_t virt_addr_t;

#define PAGE_SIZE_4K    4096ULL
#define PAGE_SIZE_2M    (2ULL * 1024ULL * 1024ULL)
#define PAGE_SIZE_1G    (1024ULL * 1024ULL * 1024ULL)

#define ALIGN_UP(val, align)   (((val) + (align) - 1) & ~((align) - 1))
#define ALIGN_DOWN(val, align) ((val) & ~((align) - 1))

#define KERNEL_VIRT_OFFSET 0xFFFFFFFF80000000ULL

#endif /* ELSEA_SHARED_TYPES64_H */

