#include "ahci64.h"
#include "../pci64.h"
#include "../serial64.h"
#include "../../memory/vmm64.h"
#include "shared/ext2/ext2.h"
#include <string.h>

static ahci_controller_state_t s_ahci;

int ahci64_init(void) {
    if (s_ahci.initialized) {
        return 0;
    }
    memset(&s_ahci, 0, sizeof(s_ahci));

    /* 1. Discover AHCI PCI Controller (Class 0x01, Subclass 0x06, Prog-IF 0x01) */
    const pci64_device_t* pci_dev = NULL;
    uint32_t dev_cnt = pci64_get_device_count();
    for (uint32_t i = 0; i < dev_cnt; i++) {
        const pci64_device_t* d = pci64_get_device(i);
        if (d && d->class_code == 0x01 && d->subclass == 0x06 && d->prog_if == 0x01) {
            pci_dev = d;
            break;
        }
    }

    if (!pci_dev) {
        serial64_print("[AHCI64] No AHCI SATA controller discovered on PCI bus.\n");
        return 0;
    }

    /* Validate BAR5 (ABAR) */
    uint64_t bar5_phys = pci_dev->bars[5].phys_base;
    if (bar5_phys == 0) {
        uint32_t b5 = pci64_read_config_32(pci_dev->segment, pci_dev->bus, pci_dev->slot, pci_dev->func, 0x24);
        if ((b5 & 0x01) == 0 && (b5 & ~0xFULL) != 0) {
            if (((b5 >> 1) & 0x03) == 0x02) {
                uint32_t b5_hi = pci64_read_config_32(pci_dev->segment, pci_dev->bus, pci_dev->slot, pci_dev->func, 0x28);
                bar5_phys = ((uint64_t)b5_hi << 32) | (b5 & ~0xFULL);
            } else {
                bar5_phys = b5 & ~0xFULL;
            }
        }
    }

    if (bar5_phys == 0) {
        serial64_print("[AHCI64] ERROR: AHCI device has invalid or missing BAR5 (ABAR)!\n");
        return -1;
    }

    s_ahci.present    = true;
    s_ahci.pci_vendor = pci_dev->vendor_id;
    s_ahci.pci_device = pci_dev->device_id;
    s_ahci.pci_bus    = pci_dev->bus;
    s_ahci.pci_slot   = pci_dev->slot;
    s_ahci.pci_func   = pci_dev->func;
    s_ahci.bar5_phys  = bar5_phys;

    serial64_printf("[AHCI64] Discovered AHCI Controller at PCI %u:%u.%u (Vendor: 0x%x, Device: 0x%x, ABAR: 0x%x)\n",
                    (uint64_t)s_ahci.pci_bus, (uint64_t)s_ahci.pci_slot, (uint64_t)s_ahci.pci_func,
                    (uint64_t)s_ahci.pci_vendor, (uint64_t)s_ahci.pci_device, s_ahci.bar5_phys);

    /* 2. Enable Bus Master & Memory Space */
    pci64_enable_bus_master(pci_dev->segment, pci_dev->bus, pci_dev->slot, pci_dev->func);

    /* 3. Map ABAR MMIO Window (16 KiB Uncached) */
    int map_res = vmm64_map_mmio(s_ahci.bar5_phys, 16384, VMM_MMIO_FLAG_UNCACHEABLE, &s_ahci.bar5_virt);
    if (map_res != 0 || s_ahci.bar5_virt == 0) {
        serial64_printf("[AHCI64] ERROR: Failed to map ABAR MMIO window: rc=%d\n", (uint64_t)map_res);
        return -2;
    }

    uint64_t abar = s_ahci.bar5_virt;

    /* 4. Read Generic Host Capabilities */
    s_ahci.cap  = *(volatile uint32_t*)(abar + 0x00);
    s_ahci.ghc  = *(volatile uint32_t*)(abar + 0x04);
    s_ahci.is   = *(volatile uint32_t*)(abar + 0x08);
    s_ahci.pi   = *(volatile uint32_t*)(abar + 0x0C);
    s_ahci.vs   = *(volatile uint32_t*)(abar + 0x10);
    s_ahci.cap2 = *(volatile uint32_t*)(abar + 0x24);

    serial64_printf("[AHCI64] HBA Generic Capabilities: CAP=0x%x, PI=0x%x, VS=0x%x, CAP2=0x%x\n",
                    (uint64_t)s_ahci.cap, (uint64_t)s_ahci.pi, (uint64_t)s_ahci.vs, (uint64_t)s_ahci.cap2);

    /* 5. BIOS/OS Handoff if supported */
    if (s_ahci.cap2 & 1) { /* BOH in CAP2 */
        serial64_print("[AHCI64] Executing BIOS/OS handoff (BOHC)...\n");
        volatile uint32_t* bohc = (volatile uint32_t*)(abar + 0x28);
        *bohc |= (1 << 1); /* Set OOS (OS Owned Semaphore) */

        for (uint32_t wait = 0; wait < 25000; wait++) {
            if ((*bohc & 1) == 0) break; /* BOS cleared */
            for (volatile int d = 0; d < 100; d++) asm volatile("pause");
        }
        s_ahci.bohc = *bohc;
    }

    /* 6. Perform Bounded HBA Reset */
    volatile uint32_t* ghc = (volatile uint32_t*)(abar + 0x04);
    *ghc |= (1U << 31); /* Ensure AE (AHCI Enable) is set */
    *ghc |= 1;          /* Initiate HR (HBA Reset) */

    for (uint32_t wait = 0; wait < 100000; wait++) {
        if ((*ghc & 1) == 0) break;
        for (volatile int d = 0; d < 100; d++) asm volatile("pause");
    }

    if ((*ghc & 1) != 0) {
        serial64_print("[AHCI64] ERROR: HBA Reset timed out!\n");
        return -3;
    }

    *ghc |= (1U << 31); /* Re-enable AHCI Mode (AE = 1) */
    serial64_print("[AHCI64] HBA successfully reset and AHCI mode enabled.\n");

    /* 7. SATA Port Discovery and Initialization */
    s_ahci.active_disk_count = 0;

    for (uint8_t p = 0; p < AHCI_MAX_PORTS; p++) {
        if ((s_ahci.pi & (1U << p)) == 0) continue;

        uint64_t port_addr = abar + 0x100 + ((uint64_t)p * 0x80);
        int rc = ahci_port_init(&s_ahci.ports[p], p, (volatile ahci_port_reg_t*)port_addr);
        if (rc != 0) {
            serial64_printf("[AHCI64] Warning: Port %u initialization returned %d\n", (uint64_t)p, (uint64_t)rc);
            continue;
        }

        /* If connected and standard SATA disk */
        if (s_ahci.ports[p].connected && s_ahci.ports[p].type == AHCI_DEV_TYPE_SATA) {
            uint8_t disk_idx = s_ahci.active_disk_count;
            if (disk_idx >= AHCI_MAX_DISKS) break;

            /* 8. ATA IDENTIFY DEVICE */
            rc = ahci_identify_device(&s_ahci.ports[p], &s_ahci.id_infos[p]);
            if (rc == 0) {
                serial64_printf("[AHCI64] Identified SATA Disk on Port %u: Model '%s', Serial '%s', Capacity %u blocks\n",
                                (uint64_t)p, s_ahci.id_infos[p].model, s_ahci.id_infos[p].serial,
                                (uint64_t)s_ahci.id_infos[p].sector_count);

                /* 9. Register Block Device */
                rc = ahci_block_init(&s_ahci.ports[p], &s_ahci.id_infos[p], disk_idx,
                                     &s_ahci.bdevs[disk_idx], &s_ahci.bdev_priv[disk_idx]);
                if (rc == 0) {
                    block_register_device(&s_ahci.bdevs[disk_idx]);

                    /* 10. GPT Partition Inspection */
                    rc = partition64_inspect(&s_ahci.bdevs[disk_idx], &s_ahci.part_tables[disk_idx]);
                    if (rc == 0 && s_ahci.part_tables[disk_idx].count > 0) {
                        s_ahci.gpt_valid[disk_idx] = true;
                        serial64_printf("[AHCI64] Discovered %u partitions on %s (Scheme: %s)\n",
                                        (uint64_t)s_ahci.part_tables[disk_idx].count, s_ahci.bdevs[disk_idx].name,
                                        (s_ahci.part_tables[disk_idx].scheme == PART_SCHEME_GPT) ? "GPT" : "MBR");

                        /* 11. Persistent EXT2 Superblock Dynamic Verification */
                        if (s_ahci.part_tables[disk_idx].root_part_index >= 0) {
                            uint32_t r_idx = (uint32_t)s_ahci.part_tables[disk_idx].root_part_index;
                            uint64_t start_lba = s_ahci.part_tables[disk_idx].entries[r_idx].start_lba;

                            uint32_t sec_size = s_ahci.bdevs[disk_idx].sector_size;
                            if (sec_size == 0) sec_size = 512;

                            /* Dynamic calculation: 1024 bytes from partition start */
                            uint64_t sb_lba_offset = 1024 / sec_size;
                            uint32_t sb_byte_offset = 1024 % sec_size;
                            uint64_t target_lba = start_lba + sb_lba_offset;

                            serial64_printf("[AHCI64] Verifying EXT2 superblock on %s (Partition Start LBA: %u, Target LBA: %u, Byte Offset: %u)...\n",
                                            s_ahci.bdevs[disk_idx].name, (uint64_t)start_lba, (uint64_t)target_lba, (uint64_t)sb_byte_offset);

                            uint8_t sb_buf[512];
                            int r_rc = s_ahci.bdevs[disk_idx].ops->read(&s_ahci.bdevs[disk_idx], target_lba, 1, sb_buf);
                            if (r_rc == BLOCK_OK) {
                                ext2_superblock_t* sb = (ext2_superblock_t*)(sb_buf + sb_byte_offset);
                                if (sb->s_magic == EXT2_SUPER_MAGIC) {
                                    serial64_printf("[AHCI64] EXT2 Superblock Verified! Magic: 0x%x, Blocks: %u, Inodes: %u\n",
                                                    (uint64_t)sb->s_magic, (uint64_t)sb->s_blocks_count, (uint64_t)sb->s_inodes_count);
                                    s_ahci.ext2_verified[disk_idx] = true;
                                } else {
                                    serial64_printf("[AHCI64] Superblock magic mismatch on %s: 0x%x (expected 0xef53)\n",
                                                    s_ahci.bdevs[disk_idx].name, (uint64_t)sb->s_magic);
                                }
                            } else {
                                serial64_printf("[AHCI64] Failed to read EXT2 superblock on %s: rc=%d\n",
                                                s_ahci.bdevs[disk_idx].name, (uint64_t)r_rc);
                            }
                        }
                    }
                    s_ahci.active_disk_count++;
                }
            }
        }
    }

    s_ahci.initialized = true;

    /* 12. Output Formatted Diagnostics Banner */
    ahci64_print_diagnostics();

    return 0;
}

void ahci64_print_diagnostics(void) {
    if (!s_ahci.present || !s_ahci.initialized) return;

    ahci_diag_hba_info_t hba;
    hba.vendor_id = s_ahci.pci_vendor;
    hba.device_id = s_ahci.pci_device;
    hba.ahci_version = s_ahci.vs;
    hba.cap = s_ahci.cap;
    hba.cap2 = s_ahci.cap2;
    hba.pi = s_ahci.pi;

    uint8_t count = 0;
    for (uint8_t p = 0; p < AHCI_MAX_PORTS; p++) {
        if (s_ahci.pi & (1U << p)) count++;
    }
    hba.port_count = count;
    hba.active_disk_count = s_ahci.active_disk_count;

    ahci_diag_print_banner(&hba, s_ahci.ports, s_ahci.id_infos, AHCI_MAX_PORTS);
}

void ahci64_test(void) {
    serial64_print("\n================================================================================\n");
    serial64_print("                     ELSEA OS Native AHCI SATA Validation Suite                \n");
    serial64_print("================================================================================\n");

    /* 1. DMA Structure & PRDT Tests */
    ahci_dma_test();

    if (!s_ahci.present || !s_ahci.initialized || s_ahci.active_disk_count == 0) {
        serial64_print("[AHCI64] No active AHCI SATA disks attached; skipping block self-tests.\n");
        serial64_print("================================================================================\n\n");
        return;
    }

    /* 2. Run block self-test for each registered SATA disk */
    for (uint8_t d = 0; d < s_ahci.active_disk_count; d++) {
        int rc = ahci_block_test(&s_ahci.bdevs[d]);
        if (rc == 0) {
            serial64_printf("[AHCI64] Hardware I/O Test on %s: PASSED (Read & Write-Protection Certified)\n", s_ahci.bdevs[d].name);
        } else {
            serial64_printf("[AHCI64] Hardware I/O Test on %s: FAILED (rc=%d)\n", s_ahci.bdevs[d].name, (uint64_t)rc);
        }

        if (s_ahci.gpt_valid[d]) {
            serial64_printf("[AHCI64] GPT Validation on %s: PASSED (%u valid partitions)\n",
                            s_ahci.bdevs[d].name, (uint64_t)s_ahci.part_tables[d].count);
        }
        if (s_ahci.ext2_verified[d]) {
            serial64_printf("[AHCI64] Persistent EXT2 Read-Only Validation on %s: PASSED\n", s_ahci.bdevs[d].name);
        }
    }

    serial64_print("================================================================================\n\n");
}

const ahci_controller_state_t* ahci64_get_state(void) {
    return &s_ahci;
}
