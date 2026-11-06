#ifndef INSTALLER_ENGINE_H
#define INSTALLER_ENGINE_H

#include <stdint.h>
#include <stddef.h>
#include "storage.h"
#include "partition_table.h"
#include "disk_manager.h"
#include "partition_manager.h"
#include "filesystem_installer.h"
#include "kernel_installer.h"
#include "initrd_installer.h"

/* Explicit Installation Engine States */
typedef enum {
    ENGINE_STATE_IDLE                     = 0,
    ENGINE_STATE_VALIDATING               = 1,
    ENGINE_STATE_WAITING_FOR_CONFIRMATION = 2,
    ENGINE_STATE_PREFLIGHT_PASSED         = 3,
    ENGINE_STATE_PREPARING                = 4,
    ENGINE_STATE_PARTITIONING             = 5,
    ENGINE_STATE_PARTITION_PASSED         = 6,
    ENGINE_STATE_FORMATTING               = 7,
    ENGINE_STATE_FORMAT_PASSED            = 8,
    ENGINE_STATE_PREPARING_ROOTFS         = 9,
    ENGINE_STATE_COPYING_KERNEL           = 10,
    ENGINE_STATE_COPYING_INITRD           = 11,
    ENGINE_STATE_INSTALLING_FILES         = 12,
    ENGINE_STATE_COPY_PASSED              = 13,
    ENGINE_STATE_INSTALLING_BOOTLOADER    = 14,
    ENGINE_STATE_VERIFYING                = 15,
    ENGINE_STATE_COMPLETED                = 16,
    ENGINE_STATE_FAILED                   = 17,
    ENGINE_STATE_CANCELLED                = 18
} installer_engine_state_t;

/* Engine Error Codes */
typedef enum {
    ENGINE_ERR_NONE             =  0,
    ENGINE_ERR_NO_DEVICE        = -1,
    ENGINE_ERR_DEVICE_OFFLINE   = -2,
    ENGINE_ERR_INVALID_CAPACITY = -3,
    ENGINE_ERR_UNCONFIRMED      = -4,
    ENGINE_ERR_IO_FAILURE       = -5,
    ENGINE_ERR_VERIFY_MISMATCH  = -6,
    ENGINE_ERR_CANCELLED        = -7,
    ENGINE_ERR_UNSUPPORTED      = -8
} installer_engine_err_t;

/* Forward declaration of installer_state_t */
struct installer_state;
typedef struct installer_state installer_state_t;

/* Engine context structure */
typedef struct installer_engine {
    installer_engine_state_t state;
    installer_engine_err_t   error_code;
    char                     error_detail[128];
    char                     current_op[96];

    /* Associated block device */
    storage_device_t*        target_device;
    partition_plan_t         partition_plan;
    partition_info_t         partition_info;
    ext2_format_params_t     format_params;
    preflight_report_t       preflight_report;

    /* Metrics and timing */
    uint32_t                 start_tick;
    uint32_t                 bytes_written;
    uint32_t                 files_written;
    uint32_t                 total_initrd_files;

    /* Bounded step iteration tracking */
    int                      step_cursor;
    int                      step_total;

    /* Safe cancellation flag */
    int                      cancel_requested;

    /* Logger new line notification */
    int                      has_new_log;
    char                     log_message[128];
} installer_engine_t;

/* State Machine Lifecycle API */
void        installer_engine_init(installer_engine_t* eng);
void        installer_engine_reset(installer_engine_t* eng);
int         installer_engine_step(installer_engine_t* eng, installer_state_t* st);
int         installer_engine_cancel(installer_engine_t* eng, installer_state_t* st);

const char* installer_engine_state_name(installer_engine_state_t state);
const char* installer_engine_err_name(installer_engine_err_t err);

/* Installation Logger API */
void        installer_logger_init(void);
void        installer_log(const char* fmt, ...);
int         installer_logger_get_line(int line_idx, char* out_buf, size_t max_len);
int         installer_logger_get_count(void);
void        installer_logger_clear(void);

#endif /* INSTALLER_ENGINE_H */

