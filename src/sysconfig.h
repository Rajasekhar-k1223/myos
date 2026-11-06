#ifndef SYSCONFIG_H
#define SYSCONFIG_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    char hostname[64];
    char root_device[32];
    char root_fstype[16];
    char version[32];
    char arch[16];
    char ui_engine[32];
    char ai_runtime[32];
    int  privacy_telemetry;
    int  is_persistent_loaded;
} sysconfig_t;

void sysconfig_init(void);
const sysconfig_t* sysconfig_get(void);
const char* sysconfig_get_hostname(void);

#endif

