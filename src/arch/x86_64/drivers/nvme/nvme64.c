#include "nvme64.h"
#include "../pci64.h"
#include "../serial64.h"
#include "../../memory/vmm64.h"
#include "shared/ext2/ext2.h"
#include <string.h>

static nvme_controller_state_t s_nvme;

static int nvme_wait_csts_rdy(uint64_t bar0, uint32_t expected_rdy, uint32_t timeout_ms) {
    uint32_t max_polls = timeout_ms * 1000;
    for (uint32_t i = 0; i < max_polls; i++) {
        uint32_t csts = *(volatile uint32_t*)(bar0 + 0x1C);
        if ((csts & 1) == expected_rdy) {
            return 0;
        }
        for (volatile int d = 0; d < 100; d++) {
            asm volatile("pause");
        }
    }
    return -1;
}

int nvme64_init(void) {
    if (s_nvme.initialized) {
        return 0;
    }
    memset(&s_nvme, 0, sizeof(s_nvme));

    /* 1. Discover NVMe PCIe Controller */
    const pci64_device_t* pci_dev = NULL;
    uint32_t dev_cnt = pci64_get_device_count();
    for (uint32_t i = 0; i < dev_cnt; i++) {
        const pci64_device_t* d = pci64_get_device(i);
        if (d && d->class_code == 0x01 && d->subclass == 0x08 && d->prog_if == 0x02) {
            pci_dev = d;
            break;
        }
    }

    if (!pci_dev) {
        serial64_print("[NVME64] No NVMe controller discovered on PCI bus.\n");
        return 0;
    }

    if (pci_dev->bar_count == 0 || pci_dev->bars[0].phys_base == 0) {
        serial64_print("[NVME64] ERROR: NVMe device has invalid BAR0!\n");
        return -1;
    }

    s_nvme.present    = true;
    s_nvme.pci_vendor = pci_dev->vendor_id;
    s_nvme.pci_device = pci_dev->device_id;
    s_nvme.pci_bus    = pci_dev->bus;
    s_nvme.pci_slot   = pci_dev->slot;
    s_nvme.pci_func   = pci_dev->func;
    s_nvme.bar0_phys  = pci_dev->bars[0].phys_base;

    serial64_printf("[NVME64] Discovered NVMe controller at PCI %u:%u.%u (Vendor: 0x%x, Device: 0x%x, BAR0: 0x%x)\n",
                    (uint64_t)s_nvme.pci_bus, (uint64_t)s_nvme.pci_slot, (uint64_t)s_nvme.pci_func,
                    (uint64_t)s_nvme.pci_vendor, (uint64_t)s_nvme.pci_device, s_nvme.bar0_phys);

    /* 2. Enable Bus Master & Memory Space */
    pci64_enable_bus_master(pci_dev->segment, pci_dev->bus, pci_dev->slot, pci_dev->func);

    /* 3. Map BAR0 MMIO Window (16 KiB) */
    int map_res = vmm64_map_mmio(s_nvme.bar0_phys, 16384, VMM_MMIO_FLAG_UNCACHEABLE, &s_nvme.bar0_virt);
    if (map_res != 0 || s_nvme.bar0_virt == 0) {
        serial64_printf("[NVME64] ERROR: Failed to map BAR0 MMIO window: rc=%d\n", map_res);
        return -2;
    }

    uint64_t bar0 = s_nvme.bar0_virt;

    /* 4. Read Capabilities */
    uint64_t cap = *(volatile uint64_t*)(bar0 + 0x00);
    s_nvme.mqes = (cap & 0xFFFF) + 1;
    uint32_t to = (uint32_t)((cap >> 24) & 0xFF);
    s_nvme.timeout_ms = (to == 0) ? 1000 : (to * 500);
    uint32_t dstrd = (uint32_t)((cap >> 32) & 0x0F);
    s_nvme.doorbell_stride = 4 << dstrd;

    serial64_printf("[NVME64] Controller Capabilities: MQES=%u, TO=%ums, DSTRD=%u bytes\n",
                    s_nvme.mqes, s_nvme.timeout_ms, s_nvme.doorbell_stride);

    /* 5. Check if Controller is already enabled; if so, disable it */
    uint32_t cc = *(volatile uint32_t*)(bar0 + 0x14);
    uint32_t csts = *(volatile uint32_t*)(bar0 + 0x1C);
    if ((cc & 1) || (csts & 1)) {
        serial64_print("[NVME64] Disabling controller prior to configuration...\n");
        *(volatile uint32_t*)(bar0 + 0x14) &= ~1U;
        if (nvme_wait_csts_rdy(bar0, 0, s_nvme.timeout_ms) != 0) {
            serial64_print("[NVME64] ERROR: Timeout waiting for CSTS.RDY == 0\n");
            return -3;
        }
    }

    /* 6. Initialize Admin Queue Pair */
    uint16_t admin_q_depth = 64;
    if (admin_q_depth > s_nvme.mqes) {
        admin_q_depth = s_nvme.mqes;
    }

    volatile uint32_t* admin_sq_db = (volatile uint32_t*)(bar0 + 0x1000);
    volatile uint32_t* admin_cq_db = (volatile uint32_t*)(bar0 + 0x1000 + (1 * s_nvme.doorbell_stride));

    int rc = nvme_queue_init(&s_nvme.admin_qp, 0, admin_q_depth, admin_sq_db, admin_cq_db);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to initialize Admin Queue: rc=%d\n", rc);
        return -4;
    }

    /* Set AQA, ASQ, ACQ */
    *(volatile uint32_t*)(bar0 + 0x24) = ((uint32_t)(admin_q_depth - 1) << 16) | (uint32_t)(admin_q_depth - 1);
    *(volatile uint64_t*)(bar0 + 0x28) = s_nvme.admin_qp.sq_dma.physical_address;
    *(volatile uint64_t*)(bar0 + 0x30) = s_nvme.admin_qp.cq_dma.physical_address;

    /* 7. Enable Controller */
    /* IOSQES = 6 (64B), IOCQES = 4 (16B), CSS = 0 (NVM), EN = 1 */
    uint32_t new_cc = (6 << 16) | (4 << 20) | 1;
    *(volatile uint32_t*)(bar0 + 0x14) = new_cc;

    if (nvme_wait_csts_rdy(bar0, 1, s_nvme.timeout_ms) != 0) {
        serial64_print("[NVME64] ERROR: Timeout waiting for CSTS.RDY == 1\n");
        return -5;
    }
    serial64_print("[NVME64] Controller successfully enabled (CSTS.RDY = 1).\n");

    /* 8. Identify Controller */
    rc = nvme_identify_controller(&s_nvme.admin_qp, &s_nvme.id_ctrl);
    if (rc != 0) {
        serial64_printf("[NVME64] Identify Controller failed: rc=%d\n", rc);
        return -6;
    }

    /* 9. Identify Namespace 1 */
    rc = nvme_identify_namespace(&s_nvme.admin_qp, 1, &s_nvme.ns);
    if (rc != 0) {
        serial64_printf("[NVME64] Identify Namespace 1 failed: rc=%d\n", rc);
        return -7;
    }

    /* 10. Create I/O Queue Pair (QID = 1) */
    uint16_t io_q_depth = 64;
    if (io_q_depth > s_nvme.mqes) {
        io_q_depth = s_nvme.mqes;
    }

    volatile uint32_t* io_sq_db = (volatile uint32_t*)(bar0 + 0x1000 + (2 * s_nvme.doorbell_stride));
    volatile uint32_t* io_cq_db = (volatile uint32_t*)(bar0 + 0x1000 + (3 * s_nvme.doorbell_stride));

    rc = nvme_queue_init(&s_nvme.io_qp, 1, io_q_depth, io_sq_db, io_cq_db);
    if (rc != 0) {
        serial64_printf("[NVME64] Failed to allocate I/O Queue DMA: rc=%d\n", rc);
        return -8;
    }

    /* Create I/O CQ (Opcode 0x05) */
    nvme_sqe_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.opc = 0x05;
    cmd.prp1 = s_nvme.io_qp.cq_dma.physical_address;
    cmd.cdw10 = ((uint32_t)(io_q_depth - 1) << 16) | 1; /* QID = 1 */
    cmd.cdw11 = 0x01; /* Physically contiguous */
    nvme_cqe_t cqe;
    rc = nvme_submit_sync(&s_nvme.admin_qp, &cmd, &cqe, 2000);
    if (rc != 0) {
        serial64_printf("[NVME64] Create I/O CQ failed: rc=%d\n", rc);
        return -9;
    }

    /* Create I/O SQ (Opcode 0x01) */
    memset(&cmd, 0, sizeof(cmd));
    cmd.opc = 0x01;
    cmd.prp1 = s_nvme.io_qp.sq_dma.physical_address;
    cmd.cdw10 = ((uint32_t)(io_q_depth - 1) << 16) | 1; /* QID = 1 */
    cmd.cdw11 = (1 << 16) | 0x01; /* CQID = 1, Physically contiguous */
    rc = nvme_submit_sync(&s_nvme.admin_qp, &cmd, &cqe, 2000);
    if (rc != 0) {
        serial64_printf("[NVME64] Create I/O SQ failed: rc=%d\n", rc);
        return -10;
    }

    serial64_printf("[NVME64] Created I/O Queue Pair QID 1 (Depth: %u)\n", io_q_depth);

    /* 11. Register Block Device */
    rc = nvme_block_init(&s_nvme.io_qp, &s_nvme.ns, &s_nvme.bdev);
    if (rc != 0) {
        serial64_printf("[NVME64] Block device init failed: rc=%d\n", rc);
        return -11;
    }

    block_register_device(&s_nvme.bdev);
    s_nvme.initialized = true;

    /* 12. Print Diagnostics */
    nvme64_print_diagnostics();

    /* 13. Partition Discovery (GPT / MBR) */
    rc = partition64_inspect(&s_nvme.bdev, &s_nvme.gpt_table);
    if (rc == 0 && s_nvme.gpt_table.count > 0) {
        s_nvme.gpt_valid = true;
        serial64_printf("[NVME64] Discovered %u partitions on %s (Scheme: %s)\n",
                        s_nvme.gpt_table.count, s_nvme.bdev.name,
                        (s_nvme.gpt_table.scheme == PART_SCHEME_GPT) ? "GPT" : "MBR");

        /* If an EXT2 root partition is discovered, verify filesystem */
        if (s_nvme.gpt_table.root_part_index >= 0) {
            uint32_t r_idx = (uint32_t)s_nvme.gpt_table.root_part_index;
            uint64_t start_lba = s_nvme.gpt_table.entries[r_idx].start_lba;
            serial64_printf("[NVME64] Found EXT2 partition at LBA %u, verifying superblock...\n", start_lba);

            uint8_t sb_buf[1024];
            int r_rc = s_nvme.bdev.ops->read(&s_nvme.bdev, start_lba + 2, 2, sb_buf);
            if (r_rc == BLOCK_OK) {
                ext2_superblock_t* sb = (ext2_superblock_t*)sb_buf;
                if (sb->s_magic == EXT2_SUPER_MAGIC) {
                    serial64_printf("[NVME64] EXT2 Superblock Verified! Magic: 0x%x, Blocks: %u, Inodes: %u\n",
                                    (uint64_t)sb->s_magic, (uint64_t)sb->s_blocks_count, (uint64_t)sb->s_inodes_count);
                    s_nvme.ext2_verified = true;
                } else {
                    serial64_printf("[NVME64] Superblock magic mismatch: 0x%x (expected 0xef53)\n", (uint64_t)sb->s_magic);
                }
            } else {
                serial64_printf("[NVME64] Failed to read EXT2 superblock: rc=%d\n", (uint64_t)r_rc);
            }
        }
    } else {
        serial64_print("[NVME64] Raw block device (no valid GPT/MBR partition table detected).\n");
    }

    return 0;
}

void nvme64_print_diagnostics(void) {
    if (!s_nvme.present || !s_nvme.initialized) {
        return;
    }
    nvme_diag_print_controller(&s_nvme.id_ctrl, &s_nvme.ns,
                               s_nvme.admin_qp.size, s_nvme.io_qp.size);
}

void nvme64_test(void) {
    serial64_print("\n================================================================================\n");
    serial64_print("                     ELSEA OS Native NVMe Storage Validation Suite             \n");
    serial64_print("================================================================================\n");

    /* 1. PRP builder unit test */
    nvme_prp_test();

    if (!s_nvme.present || !s_nvme.initialized) {
        serial64_print("[NVME64] NVMe controller not active; skipping hardware block tests.\n");
        serial64_print("================================================================================\n\n");
        return;
    }

    /* 2. Block driver self test (Read, Write Reject, Bounds) */
    int rc = nvme_block_test(&s_nvme.bdev);
    if (rc == 0) {
        serial64_print("[NVME64] Hardware I/O Test: PASSED (Read & Write-Protection Certified)\n");
    } else {
        serial64_printf("[NVME64] Hardware I/O Test: FAILED (rc=%d)\n", rc);
    }

    /* 3. Partition & EXT2 verification status */
    if (s_nvme.gpt_valid) {
        serial64_printf("[NVME64] GPT Validation: PASSED (%u valid partitions)\n", s_nvme.gpt_table.count);
    }
    if (s_nvme.ext2_verified) {
        serial64_print("[NVME64] Persistent EXT2 Read-Only Validation: PASSED\n");
    }

    serial64_print("================================================================================\n\n");
}

const nvme_controller_state_t* nvme64_get_state(void) {
    return &s_nvme;
}
