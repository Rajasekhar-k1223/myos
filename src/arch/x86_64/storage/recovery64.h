#ifndef ELSEA_ARCH_X86_64_RECOVERY64_H
#define ELSEA_ARCH_X86_64_RECOVERY64_H

#include "shared/types64.h"

typedef struct {
    bool is_active;
    bool initrd_available;
    char trigger_reason[64];
    uint32_t recovery_boot_count;
} recovery_status_t;

int                      recovery64_init(bool auto_triggered, const char* reason);
bool                     recovery64_is_active(void);
const recovery_status_t* recovery64_get_status(void);
void                     recovery64_print_diagnostic_banner(void);
void                     recovery64_list_storage(void);

#endif /* ELSEA_ARCH_X86_64_RECOVERY64_H */

