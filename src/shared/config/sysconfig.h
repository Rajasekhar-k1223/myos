#ifndef ELSEA_SHARED_SYSCONFIG_H
#define ELSEA_SHARED_SYSCONFIG_H

#include "shared/types64.h"

typedef struct {
    char hostname[64];
    char root_dev[32];
    char root_type[16];
    char theme[32];
    bool telemetry_enabled;
    int  config_version;
} sysconfig64_t;

void sysconfig64_init(void);
const sysconfig64_t* sysconfig64_get(void);

#endif /* ELSEA_SHARED_SYSCONFIG_H */

