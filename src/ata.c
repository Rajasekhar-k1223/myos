#include "ata.h"
#include "io.h"

#define ATA_DATA        0x1F0
#define ATA_ERROR       0x1F1
#define ATA_SECTOR_CNT  0x1F2
#define ATA_LBA_LO      0x1F3
#define ATA_LBA_MID     0x1F4
#define ATA_LBA_HI      0x1F5
#define ATA_DRV_HEAD    0x1F6
#define ATA_STATUS      0x1F7
#define ATA_COMMAND     0x1F7

#define ATA_TIMEOUT 0x100000

static uint16_t ata_id_words[256];
static int ata_has_id = 0;

static int ata_wait_bsy(void) {
    int t = ATA_TIMEOUT;
    while ((inb(ATA_STATUS) & 0x80) && t > 0) t--;
    return t > 0 ? 0 : -1;
}

static int ata_wait_drq(void) {
    int t = ATA_TIMEOUT;
    while (!(inb(ATA_STATUS) & 0x08) && t > 0) t--;
    return t > 0 ? 0 : -1;
}

int ata_init(void) {
    outb(ATA_DRV_HEAD, 0xA0);
    outb(ATA_SECTOR_CNT, 0);
    outb(ATA_LBA_LO, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HI, 0);
    outb(ATA_COMMAND, 0xEC);
    
    uint8_t status = inb(ATA_STATUS);
    if (status == 0) return 0;
    
    ata_wait_bsy();
    if (inb(ATA_LBA_MID) != 0 || inb(ATA_LBA_HI) != 0) return 0;
    
    ata_wait_drq();
    for (int i = 0; i < 256; i++) {
        ata_id_words[i] = inw(ATA_DATA);
    }
    ata_has_id = 1;
    
    return 1;
}

int ata_get_device_info(ata_device_info_t* info) {
    if (!info) return -1;
    if (!ata_has_id) {
        if (!ata_init()) return -1;
    }

    /* Model: words 27..46 (40 chars) */
    for (int i = 0; i < 20; i++) {
        uint16_t w = ata_id_words[27 + i];
        info->model[i * 2]     = (char)(w >> 8);
        info->model[i * 2 + 1] = (char)(w & 0xFF);
    }
    info->model[40] = '\0';
    for (int i = 39; i >= 0 && (info->model[i] == ' ' || info->model[i] == '\0'); i--) {
        info->model[i] = '\0';
    }

    /* Serial: words 10..19 (20 chars) */
    for (int i = 0; i < 10; i++) {
        uint16_t w = ata_id_words[10 + i];
        info->serial[i * 2]     = (char)(w >> 8);
        info->serial[i * 2 + 1] = (char)(w & 0xFF);
    }
    info->serial[20] = '\0';
    for (int i = 19; i >= 0 && (info->serial[i] == ' ' || info->serial[i] == '\0'); i--) {
        info->serial[i] = '\0';
    }

    /* Sector count */
    uint32_t s28 = (uint32_t)ata_id_words[60] | ((uint32_t)ata_id_words[61] << 16);
    info->supports_lba48 = (ata_id_words[83] & (1 << 10)) != 0;
    if (info->supports_lba48 && (s28 == 0x0FFFFFFF || s28 == 0)) {
        uint64_t s48 = (uint64_t)ata_id_words[100] |
                       ((uint64_t)ata_id_words[101] << 16) |
                       ((uint64_t)ata_id_words[102] << 32) |
                       ((uint64_t)ata_id_words[103] << 48);
        info->sector_count = s48 ? s48 : (uint64_t)s28;
    } else {
        info->sector_count = s28;
    }
    if (info->sector_count == 0) info->sector_count = 65536;

    info->sector_size = 512;
    info->supports_flush = 1;
    return 0;
}

int ata_flush(void) {
    if (ata_wait_bsy()) return -1;
    outb(ATA_COMMAND, 0xE7); // ATA FLUSH CACHE
    if (ata_wait_bsy()) return -1;
    if (inb(ATA_STATUS) & 0x01) return -1; // Error bit
    return 0;
}

int ata_read_sector(uint32_t lba, uint8_t* buffer) {
    if (ata_wait_bsy()) return -1;
    outb(ATA_DRV_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(ATA_SECTOR_CNT, 1);
    outb(ATA_LBA_LO, (uint8_t) lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HI, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, 0x20);
    if (ata_wait_bsy()) return -1;
    if (ata_wait_drq()) return -1;
    for (int i = 0; i < 256; i++) {
        uint16_t word = inw(ATA_DATA);
        buffer[i * 2] = (uint8_t)word;
        buffer[i * 2 + 1] = (uint8_t)(word >> 8);
    }
    return 0;
}

int ata_write_sector(uint32_t lba, uint8_t* buffer) {
    if (ata_wait_bsy()) return -1;
    outb(ATA_DRV_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(ATA_SECTOR_CNT, 1);
    outb(ATA_LBA_LO, (uint8_t) lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HI, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, 0x30);
    if (ata_wait_bsy()) return -1;
    if (ata_wait_drq()) return -1;
    for (int i = 0; i < 256; i++) {
        uint16_t word = buffer[i * 2] | (buffer[i * 2 + 1] << 8);
        outw(ATA_DATA, word);
    }
    return 0;
}
