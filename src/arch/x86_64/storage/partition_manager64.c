#include "partition_manager64.h"
#include "arch/x86_64/memory/heap64.h"
#include "arch/x86_64/kernel/string64.h"
#include "arch/x86_64/drivers/serial64.h"

static partition_manager_state_t s_part_mgr_state;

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
} __attribute__((packed)) raw_mbr_entry_t;

typedef struct {
    uint8_t  signature[8];
    uint32_t revision;
    uint32_t header_size;
    uint32_t header_crc32;
    uint32_t reserved;
    uint64_t current_lba;
    uint64_t backup_lba;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint8_t  disk_guid[16];
    uint64_t partition_entry_lba;
    uint32_t num_partition_entries;
    uint32_t sizeof_partition_entry;
    uint32_t partition_entry_array_crc32;
} __attribute__((packed)) raw_gpt_header_t;

typedef struct {
    uint8_t  type_guid[16];
    uint8_t  unique_guid[16];
    uint64_t start_lba;
    uint64_t end_lba;
    uint64_t attributes;
    uint16_t name[36];
} __attribute__((packed)) raw_gpt_entry_t;

uint32_t partition_manager_crc32(const void* data, size_t length) {
    const uint8_t* bytes = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < length; i++) {
        crc ^= bytes[i];
        for (int j = 0; j < 8; j++) {
            crc = (crc >> 1) ^ (0xEDB88320 & (-(crc & 1)));
        }
    }
    return ~crc;
}

int partition_manager_init(void) {
    memset(&s_part_mgr_state, 0, sizeof(s_part_mgr_state));
    serial64_print("[PART_MGR] Initialized Partition Manager Subsystem\n");
    return 0;
}

int partition_manager_scan_device(block_device_t* dev, disk_partition_info_t* out_info) {
    if (!dev || !out_info) return BLOCK_ERR_INVALID;
    memset(out_info, 0, sizeof(*out_info));
    out_info->dev = dev;

    uint8_t sector_buf[512];
    int err = block_device_read(dev, 0, 1, sector_buf);
    if (err != BLOCK_OK) {
        serial64_print("[PART_MGR] Failed to read LBA 0 from ");
        serial64_print(dev->name);
        serial64_print("\n");
        return err;
    }

    /* Validate MBR signature 0x55, 0xAA */
    if (sector_buf[510] != 0x55 || sector_buf[511] != 0xAA) {
        out_info->scheme = PART_SCHEME_RAW;
        serial64_print("[PART_MGR] No MBR/GPT signature on ");
        serial64_print(dev->name);
        serial64_print(" (raw device)\n");
        return BLOCK_OK;
    }

    bool has_protective_mbr = false;
    raw_mbr_entry_t* mbr_table = (raw_mbr_entry_t*)(sector_buf + 0x1BE);
    for (int i = 0; i < 4; i++) {
        if (mbr_table[i].system_id == 0xEE) {
            has_protective_mbr = true;
            break;
        }
    }

    /* If protective MBR found, inspect GPT header at LBA 1 */
    if (has_protective_mbr) {
        uint8_t gpt_sec[512];
        if (block_device_read(dev, 1, 1, gpt_sec) == BLOCK_OK) {
            if (memcmp(gpt_sec, "EFI PART", 8) == 0) {
                raw_gpt_header_t* gpt_hdr = (raw_gpt_header_t*)gpt_sec;
                out_info->scheme = PART_SCHEME_GPT;

                /* 1. Header CRC32 Validation */
                uint32_t saved_hdr_crc = gpt_hdr->header_crc32;
                uint32_t hdr_size = (gpt_hdr->header_size >= 92 && gpt_hdr->header_size <= 512) ?
                                    gpt_hdr->header_size : 92;
                gpt_hdr->header_crc32 = 0;
                uint32_t calc_hdr_crc = partition_manager_crc32(gpt_sec, hdr_size);
                gpt_hdr->header_crc32 = saved_hdr_crc;

                if (calc_hdr_crc == saved_hdr_crc) {
                    out_info->gpt_header_crc_ok = true;
                } else {
                    out_info->gpt_header_crc_ok = false;
                    serial64_print("[PART_MGR WARN] GPT Header CRC32 mismatch on ");
                    serial64_print(dev->name);
                    serial64_print("!\n");
                }

                /* 2. Partition Array CRC32 & Entry Parsing */
                uint64_t array_lba   = gpt_hdr->partition_entry_lba;
                uint32_t num_entries = gpt_hdr->num_partition_entries;
                uint32_t entry_size  = gpt_hdr->sizeof_partition_entry;

                if (entry_size >= 128 && num_entries > 0 && array_lba >= 2) {
                    uint32_t total_array_bytes = num_entries * entry_size;
                    uint8_t* array_mem = (uint8_t*)kmalloc64(total_array_bytes);
                    if (array_mem) {
                        uint32_t sectors_to_read = (total_array_bytes + 511) / 512;
                        bool read_ok = true;
                        for (uint32_t s = 0; s < sectors_to_read; s++) {
                            if (block_device_read(dev, array_lba + s, 1, array_mem + (s * 512)) != BLOCK_OK) {
                                read_ok = false;
                                break;
                            }
                        }

                        if (read_ok) {
                            uint32_t calc_array_crc = partition_manager_crc32(array_mem, total_array_bytes);
                            out_info->gpt_entries_crc_ok = (calc_array_crc == gpt_hdr->partition_entry_array_crc32);

                            /* Parse partition entries */
                            for (uint32_t i = 0; i < num_entries && out_info->partition_count < PART_MGR_MAX_PARTS; i++) {
                                raw_gpt_entry_t* g_ent = (raw_gpt_entry_t*)(array_mem + (i * entry_size));

                                bool is_empty = true;
                                for (int b = 0; b < 16; b++) {
                                    if (g_ent->type_guid[b] != 0) { is_empty = false; break; }
                                }
                                if (is_empty) continue;

                                partition64_entry_t* p = &out_info->partitions[out_info->partition_count];
                                p->index = out_info->partition_count;
                                p->start_lba = g_ent->start_lba;
                                p->end_lba   = g_ent->end_lba;
                                p->sector_count = (g_ent->end_lba >= g_ent->start_lba) ?
                                                  (g_ent->end_lba - g_ent->start_lba + 1) : 0;
                                memcpy(p->gpt_type_guid, g_ent->type_guid, 16);

                                /* Boundary validation */
                                bool within_bounds = (p->start_lba >= gpt_hdr->first_usable_lba) &&
                                                     (p->end_lba <= gpt_hdr->last_usable_lba) &&
                                                     (p->end_lba < dev->sector_count) &&
                                                     (p->sector_count > 0);
                                p->is_valid = within_bounds;

                                if (memcmp(g_ent->type_guid, s_esp_guid, 16) == 0) {
                                    p->is_esp = true;
                                } else if (memcmp(g_ent->type_guid, s_linux_fs_guid, 16) == 0) {
                                    p->is_linux_ext = true;
                                } else {
                                    /* Non-standard or generic data partition */
                                    p->is_linux_ext = true;
                                }

                                serial64_print("[PART_MGR] GPT Partition on ");
                                serial64_print(dev->name);
                                serial64_print(" #");
                                serial64_print_dec(p->index);
                                serial64_print(": LBA ");
                                serial64_print_dec(p->start_lba);
                                serial64_print("..");
                                serial64_print_dec(p->end_lba);
                                serial64_print(p->is_esp ? " (ESP)" : (p->is_linux_ext ? " (EXT2/Data)" : " (Unknown)"));
                                serial64_print("\n");

                                out_info->partition_count++;
                            }
                        }
                        kfree64(array_mem);
                    }
                }
                out_info->gpt_valid = out_info->gpt_header_crc_ok && (out_info->partition_count > 0);
                return BLOCK_OK;
            }
        }
    }

    /* Fallback: Standard MBR Parsing */
    out_info->scheme = PART_SCHEME_MBR;
    serial64_print("[PART_MGR] Parsing MBR partition table on ");
    serial64_print(dev->name);
    serial64_print("\n");

    for (int i = 0; i < 4; i++) {
        if (mbr_table[i].system_id != 0 && mbr_table[i].total_sectors > 0) {
            partition64_entry_t* p = &out_info->partitions[out_info->partition_count];
            p->index = out_info->partition_count;
            p->start_lba = mbr_table[i].relative_lba;
            p->sector_count = mbr_table[i].total_sectors;
            p->end_lba = p->start_lba + p->sector_count - 1;
            p->mbr_type = mbr_table[i].system_id;
            p->is_bootable = (mbr_table[i].boot_indicator == 0x80);

            bool within_bounds = (p->start_lba < dev->sector_count) &&
                                 (p->end_lba < dev->sector_count) &&
                                 (p->sector_count > 0);
            p->is_valid = within_bounds;

            if (p->mbr_type == 0x83) {
                p->is_linux_ext = true;
            } else if (p->mbr_type == 0xEF) {
                p->is_esp = true;
            }

            serial64_print("[PART_MGR] MBR Partition on ");
            serial64_print(dev->name);
            serial64_print(" #");
            serial64_print_dec(p->index);
            serial64_print(": Type 0x");
            serial64_print_hex(p->mbr_type);
            serial64_print(" LBA ");
            serial64_print_dec(p->start_lba);
            serial64_print("..");
            serial64_print_dec(p->end_lba);
            serial64_print(p->is_linux_ext ? " (EXT2/Data)" : "");
            serial64_print("\n");

            out_info->partition_count++;
        }
    }

    return BLOCK_OK;
}

int partition_manager_scan_all(void) {
    s_part_mgr_state.disk_count = 0;
    uint32_t dev_count = block_get_device_count();

    for (uint32_t i = 0; i < dev_count && s_part_mgr_state.disk_count < PART_MGR_MAX_DISKS; i++) {
        block_device_t* dev = block_get_device(i);
        if (!dev || !dev->is_online) continue;

        disk_partition_info_t* disk_info = &s_part_mgr_state.disks[s_part_mgr_state.disk_count];
        if (partition_manager_scan_device(dev, disk_info) == BLOCK_OK) {
            s_part_mgr_state.disk_count++;
        }
    }
    return s_part_mgr_state.disk_count;
}

const partition_manager_state_t* partition_manager_get_state(void) {
    return &s_part_mgr_state;
}

const disk_partition_info_t* partition_manager_get_disk_info(const char* dev_name) {
    if (!dev_name) return NULL;
    for (uint32_t i = 0; i < s_part_mgr_state.disk_count; i++) {
        if (s_part_mgr_state.disks[i].dev &&
            strcmp(s_part_mgr_state.disks[i].dev->name, dev_name) == 0) {
            return &s_part_mgr_state.disks[i];
        }
    }
    return NULL;
}

const partition64_entry_t* partition_manager_find_partition(const char* dev_name, uint32_t part_index) {
    const disk_partition_info_t* dinfo = partition_manager_get_disk_info(dev_name);
    if (!dinfo || part_index >= dinfo->partition_count) return NULL;
    return &dinfo->partitions[part_index];
}

