#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "wm.h"

#ifdef NO_LVGL_IN_INSTALLER_H
struct _lv_obj_t;
typedef struct _lv_obj_t lv_obj_t;
struct _lv_event_t;
typedef struct _lv_event_t lv_event_t;
typedef void (*lv_event_cb_t)(lv_event_t *);
#else
#include "lvgl.h"
#endif

#define INSTALLER_TOTAL_STEPS 20

typedef struct installer_state {
    /* Step 0-9 state */
    int selected_lang;
    int selected_kbd;
    int selected_tz;
    int license_accepted;
    int selected_disk;
    int partition_mode;
    int install_type;

    /* Step 10: Applications */
    int app_browser;
    int app_devtools;
    int app_office;
    int app_media;
    int app_games;
    int app_utilities;

    /* Step 11: User Account */
    char full_name[64];
    char username[64];
    char password[64];
    char confirm_pw[64];
    char hostname[64];
    int avatar_idx;

    /* Step 12: Security */
    int enable_fde;
    int enable_tpm;
    int enable_firewall;
    int enable_updates;
    int secure_boot;

    /* Step 13: Theme */
    int selected_theme;
    int accent_color;

    /* Step 14: Accessibility */
    int acc_high_contrast;
    int acc_large_text;
    int acc_screen_reader;
    int acc_reduce_motion;

    /* Step 15: AI Setup */
    int ai_enabled;
    int ai_runtime_type;    /* 0=Lightweight Local Assistant, 1=Remote Cloud Gateway, 2=Neural Post-Boot */
    int ai_model_selection; /* 0=Nano-8M, 1=TinyLLM-15M, 2=Cloud Endpoint */
    int ai_autostart;
    int ai_configure_later; /* 1=Configure AI after first boot */

    /* Step 16: Privacy & Diagnostics */
    int priv_telemetry;       /* 0=disabled by default */
    int priv_diagnostics;     /* 0=disabled by default */
    int priv_error_reporting; /* 0=disabled by default */
    int priv_network_privacy; /* 1=strict local-only */
    int priv_local_only;      /* 1=guarantee data stays on device */
    int priv_update_checks;   /* 0=manual only */

    /* Selected Storage Device Identity */
    uint32_t selected_device_id;
    char     selected_device_model[40];
    char     selected_device_serial[24];
    uint64_t selected_device_capacity_sectors;
    uint32_t selected_device_sector_size;

    /* Selected Partition Information */
    int      selected_partition_idx;
    uint64_t selected_partition_start_lba;
    uint64_t selected_partition_size_sectors;
    uint8_t  selected_partition_type;

    /* Step 17: Installation Authorization */
    int      install_confirmed;
    int      authorization_valid;
    uint32_t authorized_device_id;
    char     authorized_device_model[40];
    uint64_t authorized_device_capacity;

    /* Step 18: Engine Runtime State */
    int                      engine_state; /* installer_engine_state_t */
    int                      install_in_progress;
    int                      install_finished;
    int                      install_success;
    float                    install_progress_pct;
    float                    install_stage_pct;
    int                      install_current_stage;
    char                     install_stage_name[64];
    char                     install_current_file[64];
    int                      install_error_code;
    char                     install_error_msg[128];
    uint32_t                 install_bytes_written;
    uint32_t                 install_elapsed_sec;

    /* Step 19: Verification Details */
    char installed_kernel_ver[32];
    char installed_root_fs[32];
    int  bootloader_verified;
    int  root_fs_verified;
    int  kernel_verified;
    int  files_verified_count;

    int is_initialized;
} installer_state_t;

/* Global state accessor */
installer_state_t* installer_get_state(void);

/* Navigation API */
void installer_nav_init(void);
void installer_goto_step(int target_step);
void installer_register_step_window(int step, lv_obj_t* win);
lv_obj_t* installer_get_step_window(int step);
void installer_show_unimplemented_dialog(int step, const char* step_name);

/* Standard UI helpers */
lv_obj_t* installer_create_base_screen(int step_idx, const char* title, const char* subtitle);
void installer_create_nav_footer(lv_obj_t* parent, int step_idx, lv_event_cb_t on_back, lv_event_cb_t on_continue, lv_obj_t** out_cont_btn);

/* Step show declarations */
void installer_show_step0(void);
void installer_show_step1(void);
void installer_show_step2(void);
void installer_show_step3(void);
void installer_show_step4(void);
void installer_show_step5(void);
void installer_show_step6(void);
void installer_show_step7(void);
void installer_show_step8(void);
void installer_show_step9(void);
void installer_show_step10(void);
void installer_show_step11(void);
void installer_show_step12(void);
void installer_show_step13(void);
void installer_show_step14(void);
void installer_show_step15(void);
void installer_show_step16(void);
void installer_show_step17(void);
void installer_show_step18(void);
void installer_show_step19(void);
