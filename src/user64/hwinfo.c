#include "libelsea64.h"

static void print_hex4(uint16_t val) {
    const char hex[] = "0123456789ABCDEF";
    char buf[5];
    buf[0] = hex[(val >> 12) & 0xF];
    buf[1] = hex[(val >> 8) & 0xF];
    buf[2] = hex[(val >> 4) & 0xF];
    buf[3] = hex[val & 0xF];
    buf[4] = '\0';
    print(buf);
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    println("================================================================================");
    println("              ELSEA OS Native Hardware Information Utility (hwinfo)             ");
    println("================================================================================");

    int count = sys_dev_get_count();
    if (count <= 0) {
        println("[HWINFO] No devices registered in Device Manager registry.");
        return 1;
    }

    printf("[HWINFO] Total Registered Hardware Nodes: %d\n\n", count);

    println("ID   Bus       Class        State               Driver       Hardware Description");
    println("--------------------------------------------------------------------------------");

    uint32_t active_count = 0;
    uint32_t unbound_count = 0;
    uint32_t pci_count = 0;

    for (int i = 1; i <= count; i++) {
        dev_info_user_t info;
        int res = sys_dev_get_info((uint32_t)i, &info);
        if (res != 0) continue;

        if (info.state == 6) active_count++; /* ACTIVE */
        if (!info.driver_bound) unbound_count++;
        if (info.has_pci) pci_count++;

        printf("%-4d %-9s %-12s %-19s %-12s %s\n",
               info.device_id,
               dev_bus_name(info.bus_type),
               dev_class_name(info.device_class),
               dev_state_name(info.state),
               info.driver_name,
               info.description);

        if (info.has_pci) {
            print("     PCI Loc: ");
            printf("%02x:%02x.%x", info.pci_bus, info.pci_slot, info.pci_func);
            print(" | Vendor: ");
            print_hex4(info.vendor_id);
            print(" Device: ");
            print_hex4(info.device_id_code);
            printf(" | Operational: %s\n", (info.state == 6) ? "YES" : "NO");
        }

        if (info.resource_count > 0) {
            for (uint32_t r = 0; r < info.resource_count; r++) {
                dev_res_user_t rinfo;
                if (sys_dev_get_resrc(info.device_id, r, &rinfo) == 0) {
                    if (rinfo.type == 1) { /* MMIO */
                        printf("       * Res #%d [MMIO]: 0x%x len 0x%x (%s)\n",
                               rinfo.resource_id, (uint32_t)rinfo.base, (uint32_t)rinfo.length, rinfo.name);
                    } else if (rinfo.type == 4) { /* BAR */
                        printf("       * Res #%d [BAR%d]: Base 0x%x Size 0x%x (%s)\n",
                               rinfo.resource_id, rinfo.extra1, (uint32_t)rinfo.base, (uint32_t)rinfo.length,
                               rinfo.extra2 ? "I/O" : "MMIO");
                    } else if (rinfo.type == 2) { /* IRQ */
                        printf("       * Res #%d [IRQ]: Vector %d (GSI %d)\n",
                               rinfo.resource_id, (uint32_t)rinfo.base, rinfo.extra2);
                    }
                }
            }
        }
    }

    println("--------------------------------------------------------------------------------");
    printf("[HWINFO SUMMARY] Total: %d | Active: %d | Unbound: %d | PCI Peripherals: %d\n",
           count, active_count, unbound_count, pci_count);
    println("================================================================================");

    return 0;
}
