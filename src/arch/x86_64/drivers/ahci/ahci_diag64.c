#include "ahci_diag64.h"
#include "../serial64.h"

void ahci_diag_print_banner(const ahci_diag_hba_info_t* hba,
                            const ahci_port_t* ports,
                            const ahci_identify_info_t* id_infos,
                            uint8_t max_ports) {
    if (!hba) return;

    uint32_t vs_maj = (hba->ahci_version >> 16) & 0xFFFF;
    uint32_t vs_min = (hba->ahci_version >> 8) & 0xFF;

    serial64_print("\n================================================================================\n");
    serial64_print("                     ELSEA OS Native AHCI SATA Storage Diagnostic               \n");
    serial64_print("================================================================================\n");
    serial64_printf("  PCI Vendor / Device:     0x%x / 0x%x\n", (uint64_t)hba->vendor_id, (uint64_t)hba->device_id);
    serial64_printf("  AHCI Version:            %u.%u (Raw 0x%x)\n", (uint64_t)vs_maj, (uint64_t)vs_min, (uint64_t)hba->ahci_version);
    serial64_printf("  HBA Capabilities:        0x%x (64-bit DMA: %s, NCQ: %s)\n",
                    (uint64_t)hba->cap,
                    (hba->cap & (1 << 31)) ? "YES" : "NO",
                    (hba->cap & (1 << 30)) ? "YES" : "NO");
    serial64_printf("  Implemented Ports:       0x%x (Total Implemented: %u)\n", (uint64_t)hba->pi, (uint64_t)hba->port_count);
    serial64_printf("  Attached SATA Disks:     %u\n", (uint64_t)hba->active_disk_count);
    serial64_print("  Security Policy:         READ-ONLY ENFORCED (Physical writes rejected)\n");

    for (uint8_t p = 0; p < max_ports; p++) {
        if (!ports[p].implemented || !ports[p].connected) continue;

        const ahci_identify_info_t* id = &id_infos[p];
        uint64_t cap_mib = id->capacity_bytes / (1024 * 1024);
        uint64_t cap_gib = cap_mib / 1024;

        serial64_print("--------------------------------------------------------------------------------\n");
        serial64_printf("  Port Number:             %u (Link: Gen %u %s)\n",
                        (uint64_t)p, (uint64_t)ports[p].link_speed,
                        (ports[p].link_speed == 3) ? "6.0 Gbps" :
                        (ports[p].link_speed == 2) ? "3.0 Gbps" : "1.5 Gbps");
        serial64_printf("  Device Model:            %s\n", id->model[0] ? id->model : "Generic SATA Disk");
        serial64_printf("  Serial Number:           %s\n", id->serial[0] ? id->serial : "N/A");
        serial64_printf("  Firmware Revision:       %s\n", id->firmware[0] ? id->firmware : "1.0");
        serial64_printf("  Addressing Mode:         %s (Total Blocks: %u)\n",
                        id->lba48_supported ? "48-bit LBA" : "28-bit LBA", (uint64_t)id->sector_count);
        serial64_printf("  Logical Sector Size:     %u bytes\n", (uint64_t)id->sector_size);
        if (cap_gib > 0) {
            serial64_printf("  Usable Capacity:         %u GiB (%u MiB)\n", cap_gib, cap_mib);
        } else {
            serial64_printf("  Usable Capacity:         %u MiB\n", cap_mib);
        }
    }
    serial64_print("================================================================================\n\n");
}

