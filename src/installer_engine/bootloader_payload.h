#ifndef BOOTLOADER_PAYLOAD_H
#define BOOTLOADER_PAYLOAD_H

#include <stdint.h>
#include <stddef.h>

extern const uint8_t g_grub_boot_mbr[446];
extern const size_t  g_grub_boot_mbr_len;

extern const uint8_t g_grub_core_img[];
extern const size_t  g_grub_core_img_len;
extern const size_t  g_grub_core_img_sectors;

#endif /* BOOTLOADER_PAYLOAD_H */
