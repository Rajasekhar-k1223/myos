#ifndef ELSEA_ARCH_X86_64_ROOTFS64_H
#define ELSEA_ARCH_X86_64_ROOTFS64_H

#include "shared/types64.h"

int  rootfs64_init_persistent(void);
bool rootfs64_is_persistent(void);

#endif /* ELSEA_ARCH_X86_64_ROOTFS64_H */

