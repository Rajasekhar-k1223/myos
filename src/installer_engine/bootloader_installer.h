#ifndef BOOTLOADER_INSTALLER_H
#define BOOTLOADER_INSTALLER_H

#include <stdint.h>
#include <stddef.h>
#include "storage/storage.h"

#define BOOTLOADER_STAGE1_BYTES   446U
#define BOOTLOADER_CORE_CHUNK_SEC 32U

/* Initializes bootloader installer state */
int bootloader_installer_init(void);

/* Installs MBR bootstrap code to sector 0 (bytes 0..445) while preserving partition table */
int bootloader_installer_write_stage1(storage_device_t* dev);

/* Writes GRUB core image to post-MBR gap (sectors 1..303) incrementally */
int bootloader_installer_write_core_step(storage_device_t* dev, int step_idx, int* out_total_steps);

/* Read-back verifies MBR boot signature, bootstrap code, and core image */
int bootloader_installer_verify(storage_device_t* dev);

#endif /* BOOTLOADER_INSTALLER_H */

