#ifndef DISK_MANAGER_H
#define DISK_MANAGER_H

#include <stdint.h>
#include <stddef.h>
#include "storage.h"

struct installer_state;
typedef struct installer_state installer_state_t;

/* Minimum installation target disk requirements */
#define MIN_INSTALL_DISK_MB         256ULL
#define MIN_INSTALL_DISK_SECTORS    (MIN_INSTALL_DISK_MB * 1024 * 1024 / 512)
#define RECOMMENDED_DISK_MB         512ULL

/* Preflight Check Identifiers */
typedef enum {
    PREFLIGHT_CHECK_NONE              = 0,
    PREFLIGHT_CHECK_AUTH_TOKEN        = 1,
    PREFLIGHT_CHECK_DEVICE_LOOKUP     = 2,
    PREFLIGHT_CHECK_FINGERPRINT       = 3,
    PREFLIGHT_CHECK_CAPACITY          = 4,
    PREFLIGHT_CHECK_SECTOR_SIZE       = 5,
    PREFLIGHT_CHECK_RW_CAPABILITY     = 6,
    PREFLIGHT_CHECK_DRIVER_STATUS     = 7,
    PREFLIGHT_CHECK_MBR_COMPAT        = 8,
    PREFLIGHT_CHECK_FOOTPRINT         = 9,
    PREFLIGHT_CHECK_KERNEL_IMAGE      = 10,
    PREFLIGHT_CHECK_INITRD_IMAGE      = 11,
    PREFLIGHT_CHECK_FILESYSTEM        = 12,
    PREFLIGHT_CHECK_BOOTLOADER_PREREQ = 13,
    PREFLIGHT_CHECK_LAYOUT_CONFIG     = 14,
    PREFLIGHT_CHECK_CACHE_FLUSH       = 15,
    PREFLIGHT_CHECK_MAX               = 16
} preflight_check_id_t;

typedef struct {
    int          all_passed;
    int          failed_check_id;
    char         failed_check_name[48];
    char         failure_reason[128];
    
    /* Device snapshot verified */
    uint32_t     device_id;
    char         device_name[16];
    char         device_model[40];
    char         device_serial[24];
    uint64_t     sector_count;
    uint32_t     capacity_mb;
    uint32_t     sector_size;
    
    /* System payload footprint */
    uint32_t     kernel_size_bytes;
    uint32_t     initrd_size_bytes;
    uint32_t     total_estimated_mb;
    
    /* Check status flags for each of the 15 checks */
    uint8_t      check_passed[PREFLIGHT_CHECK_MAX];
} preflight_report_t;

/* Run all 15 preflight validation checks */
int         disk_manager_preflight_validate(installer_state_t* st, preflight_report_t* report);
const char* disk_manager_check_name(preflight_check_id_t id);

#endif /* DISK_MANAGER_H */
