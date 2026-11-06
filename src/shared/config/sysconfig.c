#include "sysconfig.h"
#include "shared/vfs/vfs.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static sysconfig64_t s_config;

void sysconfig64_init(void) {
    memset(&s_config, 0, sizeof(s_config));
    strncpy(s_config.hostname, "elseaos", sizeof(s_config.hostname) - 1);
    strncpy(s_config.root_dev, "/dev/sda1", sizeof(s_config.root_dev) - 1);
    strncpy(s_config.root_type, "ext2", sizeof(s_config.root_type) - 1);
    strncpy(s_config.theme, "dark_emerald", sizeof(s_config.theme) - 1);
    s_config.config_version = 2;
    s_config.telemetry_enabled = false;

    /* 1. Parse /etc/hostname */
    uint8_t* host_buf = NULL;
    size_t host_sz = 0;
    if (vfs64_read_all("/etc/hostname", &host_buf, &host_sz) == 0 && host_sz > 0) {
        size_t c = 0;
        while (c < host_sz && host_buf[c] != '\n' && host_buf[c] != '\r' && c < 63) {
            s_config.hostname[c] = (char)host_buf[c];
            c++;
        }
        s_config.hostname[c] = '\0';
        vfs64_free_read_all(host_buf);
    }
    serial64_print("[CONF64] Hostname loaded: '");
    serial64_print(s_config.hostname);
    serial64_print("'\n");

    /* 2. Parse /etc/fstab */
    uint8_t* fstab_buf = NULL;
    size_t fstab_sz = 0;
    if (vfs64_read_all("/etc/fstab", &fstab_buf, &fstab_sz) == 0 && fstab_sz > 0) {
        serial64_print("[CONF64] fstab present (");
        serial64_print_dec(fstab_sz);
        serial64_print(" bytes)\n");
        vfs64_free_read_all(fstab_buf);
    }

    /* 3. Parse /etc/elsea.conf */
    uint8_t* elsea_conf = NULL;
    size_t conf_sz = 0;
    if (vfs64_read_all("/etc/elsea.conf", &elsea_conf, &conf_sz) == 0 && conf_sz > 0) {
        serial64_print("[CONF64] elsea.conf loaded (");
        serial64_print_dec(conf_sz);
        serial64_print(" bytes)\n");
        vfs64_free_read_all(elsea_conf);
    }
}

const sysconfig64_t* sysconfig64_get(void) {
    return &s_config;
}

