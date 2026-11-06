#pragma once
#include <stdint.h>

typedef struct {
    uint64_t sector_count;
    uint32_t sector_size;
    char     model[41];
    char     serial[21];
    int      supports_lba48;
    int      supports_flush;
} ata_device_info_t;

int ata_init(void);
int ata_get_device_info(ata_device_info_t* info);
int ata_flush(void);
int ata_read_sector(uint32_t lba, uint8_t* buffer);
int ata_write_sector(uint32_t lba, uint8_t* buffer);
