#include "storage_ata64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

#define ATA_PORT_DATA         0x1F0
#define ATA_PORT_ERROR        0x1F1
#define ATA_PORT_FEATURES     0x1F1
#define ATA_PORT_SECTOR_CNT   0x1F2
#define ATA_PORT_LBA_LO       0x1F3
#define ATA_PORT_LBA_MID      0x1F4
#define ATA_PORT_LBA_HI       0x1F5
#define ATA_PORT_DRV_HEAD     0x1F6
#define ATA_PORT_STATUS       0x1F7
#define ATA_PORT_COMMAND      0x1F7
#define ATA_PORT_ALT_STATUS   0x3F6

#define ATA_CMD_READ_PIO      0x20
#define ATA_CMD_READ_PIO_EXT  0x24
#define ATA_CMD_WRITE_PIO     0x30
#define ATA_CMD_WRITE_PIO_EXT 0x34
#define ATA_CMD_IDENTIFY      0xEC
#define ATA_CMD_FLUSH         0xE7
#define ATA_CMD_FLUSH_EXT     0xEA

#define ATA_STATUS_ERR  0x01
#define ATA_STATUS_DRQ  0x08
#define ATA_STATUS_DF   0x20
#define ATA_STATUS_RDY  0x40
#define ATA_STATUS_BSY  0x80

#define ATA_TIMEOUT     1000000

static inline uint8_t inb(uint16_t port) {
    uint8_t v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static inline void outb(uint16_t port, uint8_t v) {
    __asm__ volatile ("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t v;
    __asm__ volatile ("inw %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static inline void outw(uint16_t port, uint16_t v) {
    __asm__ volatile ("outw %0, %1" : : "a"(v), "Nd"(port));
}

static int ata_wait_ready(void) {
    for (int i = 0; i < ATA_TIMEOUT; i++) {
        uint8_t s = inb(ATA_PORT_STATUS);
        if (!(s & ATA_STATUS_BSY) && (s & ATA_STATUS_RDY)) return 0;
    }
    return -1;
}

static int ata_wait_drq(void) {
    for (int i = 0; i < ATA_TIMEOUT; i++) {
        uint8_t s = inb(ATA_PORT_STATUS);
        if (s & ATA_STATUS_ERR) return -1;
        if (!(s & ATA_STATUS_BSY) && (s & ATA_STATUS_DRQ)) return 0;
    }
    return -1;
}

static block_device_t s_ata_dev;

static int ata64_read_sector28(uint32_t lba, void* buf) {
    if (ata_wait_ready() != 0) return BLOCK_ERR_TIMEOUT;

    outb(ATA_PORT_DRV_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(ATA_PORT_SECTOR_CNT, 1);
    outb(ATA_PORT_LBA_LO, (uint8_t)lba);
    outb(ATA_PORT_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_PORT_LBA_HI, (uint8_t)(lba >> 16));
    outb(ATA_PORT_COMMAND, ATA_CMD_READ_PIO);

    if (ata_wait_drq() != 0) return BLOCK_ERR_IO;

    uint16_t* ptr = (uint16_t*)buf;
    for (int i = 0; i < 256; i++) {
        ptr[i] = inw(ATA_PORT_DATA);
    }
    return BLOCK_OK;
}

static int ata64_write_sector28(uint32_t lba, const void* buf) {
    if (ata_wait_ready() != 0) return BLOCK_ERR_TIMEOUT;

    outb(ATA_PORT_DRV_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(ATA_PORT_SECTOR_CNT, 1);
    outb(ATA_PORT_LBA_LO, (uint8_t)lba);
    outb(ATA_PORT_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_PORT_LBA_HI, (uint8_t)(lba >> 16));
    outb(ATA_PORT_COMMAND, ATA_CMD_WRITE_PIO);

    if (ata_wait_drq() != 0) return BLOCK_ERR_IO;

    const uint16_t* ptr = (const uint16_t*)buf;
    for (int i = 0; i < 256; i++) {
        outw(ATA_PORT_DATA, ptr[i]);
    }

    outb(ATA_PORT_COMMAND, ATA_CMD_FLUSH);
    if (ata_wait_ready() != 0) return BLOCK_ERR_TIMEOUT;

    return BLOCK_OK;
}

static int ata64_op_read(block_device_t* dev, uint64_t lba, uint32_t count, void* buf) {
    if (!dev || !buf) return BLOCK_ERR_INVALID;
    if (!block_device_check_bounds(dev, lba, count)) return BLOCK_ERR_BOUNDS;

    uint8_t* dst = (uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        int err = ata64_read_sector28((uint32_t)(lba + i), dst + (i * 512));
        if (err != BLOCK_OK) return err;
    }
    return BLOCK_OK;
}

static int ata64_op_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buf) {
    if (!dev || !buf) return BLOCK_ERR_INVALID;
    if (!block_device_check_bounds(dev, lba, count)) return BLOCK_ERR_BOUNDS;
    if (dev->read_only) return BLOCK_ERR_READONLY;

    const uint8_t* src = (const uint8_t*)buf;
    for (uint32_t i = 0; i < count; i++) {
        int err = ata64_write_sector28((uint32_t)(lba + i), src + (i * 512));
        if (err != BLOCK_OK) return err;
    }
    return BLOCK_OK;
}

static int ata64_op_flush(block_device_t* dev) {
    if (!dev) return BLOCK_ERR_INVALID;
    outb(ATA_PORT_COMMAND, ATA_CMD_FLUSH);
    if (ata_wait_ready() != 0) return BLOCK_ERR_TIMEOUT;
    return BLOCK_OK;
}

static int ata64_op_identify(block_device_t* dev) {
    if (!dev) return BLOCK_ERR_INVALID;

    outb(ATA_PORT_DRV_HEAD, 0xA0);
    outb(ATA_PORT_SECTOR_CNT, 0);
    outb(ATA_PORT_LBA_LO, 0);
    outb(ATA_PORT_LBA_MID, 0);
    outb(ATA_PORT_LBA_HI, 0);
    outb(ATA_PORT_COMMAND, ATA_CMD_IDENTIFY);

    uint8_t s = inb(ATA_PORT_STATUS);
    if (s == 0) return BLOCK_ERR_IO; /* No device on bus */

    if (ata_wait_drq() != 0) return BLOCK_ERR_TIMEOUT;

    uint16_t id_words[256];
    for (int i = 0; i < 256; i++) {
        id_words[i] = inw(ATA_PORT_DATA);
    }

    /* Total sectors in LBA28 (words 60-61) */
    uint32_t sectors28 = (uint32_t)id_words[60] | ((uint32_t)id_words[61] << 16);
    /* Total sectors in LBA48 (words 100-103) */
    uint64_t sectors48 = (uint64_t)id_words[100] |
                         ((uint64_t)id_words[101] << 16) |
                         ((uint64_t)id_words[102] << 32) |
                         ((uint64_t)id_words[103] << 48);

    dev->sector_count = (sectors48 > 0) ? sectors48 : (uint64_t)sectors28;
    if (dev->sector_count == 0) dev->sector_count = 1048576; /* Default 512 MB */
    dev->sector_size  = 512;
    dev->is_online    = true;
    dev->read_only    = false;

    /* Model string (words 27-46, byte-swapped) */
    char* model = dev->model;
    for (int i = 0; i < 20; i++) {
        model[i * 2]     = (char)(id_words[27 + i] >> 8);
        model[i * 2 + 1] = (char)(id_words[27 + i] & 0xFF);
    }
    model[39] = '\0';

    return BLOCK_OK;
}

static const block_device_ops_t s_ata_ops = {
    .read     = ata64_op_read,
    .write    = ata64_op_write,
    .flush    = ata64_op_flush,
    .identify = ata64_op_identify
};

int storage_ata64_init(void) {
    serial64_print("[ATA64] Probing Primary IDE Master drive...\n");
    memset(&s_ata_dev, 0, sizeof(s_ata_dev));
    strncpy(s_ata_dev.name, "sda", sizeof(s_ata_dev.name) - 1);
    s_ata_dev.type = BLOCK_DEV_ATA;
    s_ata_dev.ops  = &s_ata_ops;

    int rc = ata64_op_identify(&s_ata_dev);
    if (rc != BLOCK_OK) {
        serial64_print("[ATA64] Warning: No ATA drive detected on Primary IDE.\n");
        return rc;
    }

    return block_register_device(&s_ata_dev);
}

