#ifndef KERNEL_INSTALLER_H
#define KERNEL_INSTALLER_H

#include <stdint.h>
#include <stddef.h>
#include "storage/storage.h"

#define KERNEL_SOURCE_ADDRESS 0x00100000U
#define KERNEL_PAYLOAD_SIZE   4153992U /* Exact elsea.bin build size */
#define KERNEL_COPY_STEPS     8

int kernel_installer_init(void);
int kernel_installer_copy_step(storage_device_t* dev, uint32_t start_lba, int step_idx, int* out_total_steps);
int kernel_installer_verify(storage_device_t* dev, uint32_t start_lba);

#endif /* KERNEL_INSTALLER_H */

