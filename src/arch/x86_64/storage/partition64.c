#include "partition64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

/* Standard GUIDs */
static const uint8_t s_esp_guid[16] = {
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
    0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
};

static const uint8_t s_linux_fs_guid[16] = {
    0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
    0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4
};

typedef struct {
    uint8_t  boot_indicator;
    uint8_t  start_head;
    uint8_t  start_sector;
    uint8_t  start_cylinder;
    uint8_t  system_id;
    uint8_t  end_head;
    uint8_t  end_sector;
    uint8_t  end_cylinder;
    uint32_t relative_lba;
    uint32_t total_sectors;
} __attribute__((packed)) mbr_entry_raw_t;

typedef struct {
    uint8_t  type_guid[16];
    uint8_t  unique_guid[16];
    uint64_t start_lba;
    uint64_t end_lba;
    uint64_t attributes;
    uint16_t name[36];
} __attribute__((packed)) gpt_entry_raw_t;

int partition64_inspect(block_device_t* dev, partition64_table_t* table) {
    if (!dev || !table) return BLOCK_ERR_INVALID;
    memset(table, 0, sizeof(*table));
    table->root_part_index = -1;

    uint8_t sector_buf[512];
    int err = dev->ops->read(dev, 0, 1, sector_buf);
    if (err != BLOCK_OK) {
        serial64_print("[PART64] Failed to read LBA 0 from ");
        serial64_print(dev->name);
        serial64_print("\n");
        return err;
    }

    /* Check MBR signature 0x55, 0xAA */
    if (sector_buf[510] != 0x55 || sector_buf[511] != 0xAA) {
        table->scheme = PART_SCHEME_RAW;
        serial64_print("[PART64] No valid MBR signature on ");
        serial64_print(dev->name);
        serial64_print("\n");
        return BLOCK_OK;
    }

    bool has_gpt_protective = false;
    mbr_entry_raw_t* mbr_entries = (mbr_entry_raw_t*)(sector_buf + 0x1BE);

    for (int i = 0; i < 4; i++) {
        if (mbr_entries[i].system_id == 0xEE) {
            has_gpt_protective = true;
        }
    }

    /* Check for GPT header at LBA 1 if protective MBR found */
    if (has_gpt_protective) {
        uint8_t gpt_header[512];
        if (dev->ops->read(dev, 1, 1, gpt_header) == BLOCK_OK) {
            if (memcmp(gpt_header, "EFI PART", 8) == 0) {
                table->scheme = PART_SCHEME_GPT;
                serial64_print("[PART64] Valid GPT signature confirmed on ");
                serial64_print(dev->name);
                serial64_print("\n");

                uint64_t part_array_lba = *(uint64_t*)(gpt_header + 72);
                uint32_t num_entries    = *(uint32_t*)(gpt_header + 80);
                uint32_t entry_size     = *(uint32_t*)(gpt_header + 84);

                if (entry_size >= 128 && num_entries > 0 && part_array_lba >= 2) {
                    uint8_t entry_buf[512];
                    uint32_t entries_per_sector = 512 / entry_size;

                    for (uint32_t i = 0; i < num_entries && table->count < PARTITION64_MAX_ENTRIES; i++) {
                        uint64_t sec = part_array_lba + (i / entries_per_sector);
                        uint32_t off = (i % entries_per_sector) * entry_size;

                        if (dev->ops->read(dev, sec, 1, entry_buf) != BLOCK_OK) break;
                        gpt_entry_raw_t* gpt_e = (gpt_entry_raw_t*)(entry_buf + off);

                        /* Check if entry is unused (all zero type GUID) */
                        bool all_zero = true;
                        for (int b = 0; b < 16; b++) {
                            if (gpt_e->type_guid[b] != 0) { all_zero = false; break; }
                        }
                        if (all_zero) continue;

                        partition64_entry_t* p = &table->entries[table->count];
                        p->index = table->count;
                        p->start_lba = gpt_e->start_lba;
                        p->end_lba   = gpt_e->end_lba;
                        p->sector_count = (gpt_e->end_lba >= gpt_e->start_lba) ? (gpt_e->end_lba - gpt_e->start_lba + 1) : 0;
                        p->is_valid  = true;
                        memcpy(p->gpt_type_guid, gpt_e->type_guid, 16);

                        if (memcmp(gpt_e->type_guid, s_esp_guid, 16) == 0) {
                            p->is_esp = true;
                        } else {
                            /* Treat any non-ESP data partition on our disk as potential rootfs */
                            p->is_linux_ext = true;
                            if (table->root_part_index < 0) {
                                table->root_part_index = (int)table->count;
                            }
                        }

                        serial64_print("[PART64] GPT Part #");
                        serial64_print_dec(p->index);
                        serial64_print(": LBA ");
                        serial64_print_dec(p->start_lba);
                        serial64_print("..");
                        serial64_print_dec(p->end_lba);
                        serial64_print(p->is_esp ? " (ESP)" : (p->is_linux_ext ? " (Rootfs EXT2)" : ""));
                        serial64_print("\n");

                        table->count++;
                    }
                    return BLOCK_OK;
                }
            }
        }
    }

    /* MBR Parsing */
    table->scheme = PART_SCHEME_MBR;
    serial64_print("[PART64] Parsing MBR partition table on ");
    serial64_print(dev->name);
    serial64_print("\n");

    for (int i = 0; i < 4; i++) {
        if (mbr_entries[i].system_id != 0 && mbr_entries[i].total_sectors > 0) {
            partition64_entry_t* p = &table->entries[table->count];
            p->index = table->count;
            p->start_lba = mbr_entries[i].relative_lba;
            p->sector_count = mbr_entries[i].total_sectors;
            p->end_lba = p->start_lba + p->sector_count - 1;
            p->mbr_type = mbr_entries[i].system_id;
            p->is_bootable = (mbr_entries[i].boot_indicator == 0x80);
            p->is_valid = true;

            if (p->mbr_type == 0x83) {
                p->is_linux_ext = true;
                if (table->root_part_index < 0) {
                    table->root_part_index = (int)table->count;
                }
            } else if (p->mbr_type == 0xEF) {
                p->is_esp = true;
            }

            serial64_print("[PART64] MBR Part #");
            serial64_print_dec(p->index);
            serial64_print(": Type 0x");
            serial64_print_hex(p->mbr_type);
            serial64_print(" LBA ");
            serial64_print_dec(p->start_lba);
            serial64_print("..");
            serial64_print_dec(p->end_lba);
            serial64_print(p->is_linux_ext ? " (Linux EXT2)" : "");
            serial64_print("\n");

            table->count++;
        }
    }

    return BLOCK_OK;
}

