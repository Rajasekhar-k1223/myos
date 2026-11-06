#ifndef INITRD_INSTALLER_H
#define INITRD_INSTALLER_H

#include <stdint.h>
#include <stddef.h>
#include "storage/storage.h"

#define INITRD_COPY_STEPS 26

int initrd_installer_init(void);
int initrd_installer_create_root_tree(storage_device_t* dev, uint32_t start_lba);
int initrd_installer_write_configs(storage_device_t* dev, uint32_t start_lba);
int initrd_installer_copy_step(storage_device_t* dev, uint32_t start_lba, int step_idx, int* out_total_steps);
int initrd_installer_extract_binaries(storage_device_t* dev, uint32_t start_lba);
int initrd_installer_verify(storage_device_t* dev, uint32_t start_lba);

#endif /* INITRD_INSTALLER_H */

