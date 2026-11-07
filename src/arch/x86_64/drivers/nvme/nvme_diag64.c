#include "nvme_diag64.h"
#include "../serial64.h"
#include <string.h>

static void trim_nvme_string(const char* src, size_t len, char* dst, size_t dst_len) {
    if (dst_len == 0) return;
    size_t copy_len = (len < dst_len - 1) ? len : (dst_len - 1);
    memcpy(dst, src, copy_len);
    dst[copy_len] = '\0';

    /* Trim trailing spaces */
    while (copy_len > 0 && (dst[copy_len - 1] == ' ' || dst[copy_len - 1] == '\0')) {
        dst[copy_len - 1] = '\0';
        copy_len--;
    }
}

void nvme_diag_print_controller(const nvme_id_controller_t* id, const nvme_namespace_t* ns,
                                uint16_t admin_q_depth, uint16_t io_q_depth) {
    if (!id) return;

    char mn[41];
    char sn[21];
    char fr[9];
    trim_nvme_string(id->mn, sizeof(id->mn), mn, sizeof(mn));
    trim_nvme_string(id->sn, sizeof(id->sn), sn, sizeof(sn));
    trim_nvme_string(id->fr, sizeof(id->fr), fr, sizeof(fr));

    serial64_print("\n================================================================================\n");
    serial64_print("                     ELSEA OS Native NVMe Storage Diagnostic                   \n");
    serial64_print("================================================================================\n");
    serial64_printf("  Controller Model:        %s\n", mn[0] ? mn : "QEMU NVMe Controller");
    serial64_printf("  Serial Number:           %s\n", sn[0] ? sn : "NVME-0001");
    serial64_printf("  Firmware Revision:       %s\n", fr[0] ? fr : "1.0");
    serial64_printf("  PCI Vendor / Subsystem:  0x%x / 0x%x\n", (uint64_t)id->vid, (uint64_t)id->ssvid);
    serial64_printf("  IEEE OUI Identifier:     %x-%x-%x\n", (uint64_t)id->ieee[0], (uint64_t)id->ieee[1], (uint64_t)id->ieee[2]);
    serial64_printf("  Total Namespaces:        %u\n", (uint64_t)id->nn);
    serial64_printf("  Admin Queue Depth:       %u entries (SQ/CQ)\n", (uint64_t)admin_q_depth);
    serial64_printf("  I/O Queue Depth:         %u entries (SQ/CQ)\n", (uint64_t)io_q_depth);
    serial64_print("  Security Policy:         READ-ONLY ENFORCED (Physical writes rejected)\n");

    if (ns && ns->active) {
        uint64_t cap_mib = ns->capacity_bytes / (1024 * 1024);
        uint64_t cap_gib = cap_mib / 1024;
        serial64_print("--------------------------------------------------------------------------------\n");
        serial64_printf("  Namespace ID:            %u (Active)\n", (uint64_t)ns->nsid);
        serial64_printf("  Total LBA Blocks:        %u\n", ns->block_count);
        serial64_printf("  Logical Block Size:      %u bytes\n", (uint64_t)ns->block_size);
        if (cap_gib > 0) {
            serial64_printf("  Usable Capacity:         %u GiB (%u MiB)\n", cap_gib, cap_mib);
        } else {
            serial64_printf("  Usable Capacity:         %u MiB\n", cap_mib);
        }
    }
    serial64_print("================================================================================\n\n");
}
