#include "sysconfig.h"
#include "vfs.h"
#include "kernel.h"
#include "string.h"
#include "kheap.h"

static sysconfig_t g_sysconfig;

static void trim_line(char* s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
}

void sysconfig_init(void) {
    /* Initialize defaults */
    memset(&g_sysconfig, 0, sizeof(g_sysconfig));
    strcpy(g_sysconfig.hostname, "elseaos");
    strcpy(g_sysconfig.root_device, "/dev/sda1");
    strcpy(g_sysconfig.root_fstype, "ext2");
    strcpy(g_sysconfig.version, "2.0");
    strcpy(g_sysconfig.arch, "i386");
    strcpy(g_sysconfig.ui_engine, "lvgl8");
    strcpy(g_sysconfig.ai_runtime, "local");
    g_sysconfig.privacy_telemetry = 0;
    g_sysconfig.is_persistent_loaded = 0;

    uint8_t* buf = NULL;
    size_t sz = 0;
    int is_malloc = 0;

    /* 1. Load /etc/hostname */
    if (vfs_read_all("/etc/hostname", &buf, &sz, &is_malloc) == 0 && sz > 0) {
        char hbuf[64];
        size_t cp = sz < 63 ? sz : 63;
        memcpy(hbuf, buf, cp);
        hbuf[cp] = '\0';
        trim_line(hbuf);
        if (strlen(hbuf) > 0) {
            strncpy(g_sysconfig.hostname, hbuf, sizeof(g_sysconfig.hostname) - 1);
            g_sysconfig.hostname[sizeof(g_sysconfig.hostname) - 1] = '\0';
            terminal_printf("[CONF] Hostname loaded: '%s'\n", g_sysconfig.hostname);
        }
        vfs_free_read_all(buf, is_malloc);
    } else {
        terminal_printf("[CONF] Using default hostname: '%s'\n", g_sysconfig.hostname);
    }

    /* 2. Load /etc/fstab */
    buf = NULL; sz = 0; is_malloc = 0;
    if (vfs_read_all("/etc/fstab", &buf, &sz, &is_malloc) == 0 && sz > 0) {
        char* line_buf = (char*)kmalloc(sz + 1);
        if (line_buf) {
            memcpy(line_buf, buf, sz);
            line_buf[sz] = '\0';
            char* p = line_buf;
            while (*p) {
                while (*p == ' ' || *p == '\t') p++;
                if (*p == '#' || *p == '\n' || *p == '\r') {
                    while (*p && *p != '\n') p++;
                    if (*p == '\n') p++;
                    continue;
                }
                char dev[32] = {0}, mnt[32] = {0}, fs[16] = {0};
                int matched = 0;
                char* token = p;
                while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
                if (*p) {
                    size_t l = p - token;
                    if (l < sizeof(dev)) { memcpy(dev, token, l); dev[l] = '\0'; matched++; }
                }
                while (*p == ' ' || *p == '\t') p++;
                token = p;
                while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
                if (*p) {
                    size_t l = p - token;
                    if (l < sizeof(mnt)) { memcpy(mnt, token, l); mnt[l] = '\0'; matched++; }
                }
                while (*p == ' ' || *p == '\t') p++;
                token = p;
                while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
                if (*p) {
                    size_t l = p - token;
                    if (l < sizeof(fs)) { memcpy(fs, token, l); fs[l] = '\0'; matched++; }
                }
                if (matched >= 3 && strcmp(mnt, "/") == 0) {
                    strncpy(g_sysconfig.root_device, dev, sizeof(g_sysconfig.root_device) - 1);
                    g_sysconfig.root_device[sizeof(g_sysconfig.root_device) - 1] = '\0';
                    strncpy(g_sysconfig.root_fstype, fs, sizeof(g_sysconfig.root_fstype) - 1);
                    g_sysconfig.root_fstype[sizeof(g_sysconfig.root_fstype) - 1] = '\0';
                    terminal_printf("[CONF] Root mount: %s on %s type %s\n", dev, mnt, fs);
                }
                while (*p && *p != '\n') p++;
                if (*p == '\n') p++;
            }
            kfree(line_buf);
        }
        vfs_free_read_all(buf, is_malloc);
    }

    /* 3. Load /etc/elsea.conf */
    buf = NULL; sz = 0; is_malloc = 0;
    if (vfs_read_all("/etc/elsea.conf", &buf, &sz, &is_malloc) == 0 && sz > 0) {
        char* cbuf = (char*)kmalloc(sz + 1);
        if (cbuf) {
            memcpy(cbuf, buf, sz);
            cbuf[sz] = '\0';
            char* line = cbuf;
            while (line && *line) {
                char* next = strchr(line, '\n');
                if (next) *next = '\0';
                trim_line(line);

                char* eq = strchr(line, '=');
                if (eq) {
                    *eq = '\0';
                    char* key = line;
                    trim_line(key);
                    char* val = eq + 1;
                    while (*val == ' ' || *val == '\t') val++;
                    trim_line(val);
                    if (strcmp(key, "VERSION") == 0) {
                        strncpy(g_sysconfig.version, val, sizeof(g_sysconfig.version) - 1);
                        g_sysconfig.version[sizeof(g_sysconfig.version) - 1] = '\0';
                    } else if (strcmp(key, "ARCH") == 0) {
                        strncpy(g_sysconfig.arch, val, sizeof(g_sysconfig.arch) - 1);
                        g_sysconfig.arch[sizeof(g_sysconfig.arch) - 1] = '\0';
                    } else if (strcmp(key, "UI") == 0) {
                        strncpy(g_sysconfig.ui_engine, val, sizeof(g_sysconfig.ui_engine) - 1);
                        g_sysconfig.ui_engine[sizeof(g_sysconfig.ui_engine) - 1] = '\0';
                    } else if (strcmp(key, "AI_RUNTIME") == 0) {
                        strncpy(g_sysconfig.ai_runtime, val, sizeof(g_sysconfig.ai_runtime) - 1);
                        g_sysconfig.ai_runtime[sizeof(g_sysconfig.ai_runtime) - 1] = '\0';
                    } else if (strcmp(key, "PRIVACY_TELEMETRY") == 0) {
                        g_sysconfig.privacy_telemetry = (val[0] == '1' || val[0] == 'y' || val[0] == 'Y') ? 1 : 0;
                    }
                }
                line = next ? (next + 1) : NULL;
            }
            kfree(cbuf);
            g_sysconfig.is_persistent_loaded = 1;
            terminal_printf("[CONF] System config: v%s (%s), UI=%s, Telemetry=%d\n",
                            g_sysconfig.version, g_sysconfig.arch,
                            g_sysconfig.ui_engine, g_sysconfig.privacy_telemetry);
        }
        vfs_free_read_all(buf, is_malloc);
    }
}

const sysconfig_t* sysconfig_get(void) {
    return &g_sysconfig;
}

const char* sysconfig_get_hostname(void) {
    return g_sysconfig.hostname;
}

