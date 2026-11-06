#ifndef ELSEA_ARCH_X86_64_INITRD64_H
#define ELSEA_ARCH_X86_64_INITRD64_H

#include "shared/types64.h"
#include "shared/boot_info.h"

bool initrd64_init(const elsea_uefi_boot_info_t* bi);
bool initrd64_is_mounted(void);

#endif /* ELSEA_ARCH_X86_64_INITRD64_H */
