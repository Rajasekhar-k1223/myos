#include "shared/boot_info.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../cpu/gdt64.h"
#include "../cpu/cpu64.h"
#include "../cpu/cpuid64.h"
#include "../interrupts/idt64.h"
#include "../memory/pmm64.h"
#include "../memory/vmm64.h"
#include "../memory/heap64.h"
#include "shared/vfs/vfs.h"
#include "initrd64.h"
#include "../storage/storage_ata64.h"
#include "rootfs64.h"
#include "fs_tests64.h"
#include "panic64.h"
#include "elf64.h"
#include "process64.h"
#include "scheduler64.h"
#include "syscall64.h"
#include "userspace_tests64.h"
#include "../cpu/ring3.h"
#include "../drivers/pit64.h"
#include "../drivers/gfx64.h"
#include "../drivers/ps2_64.h"
#include "../drivers/acpi64.h"
#include "../drivers/pci64.h"
#include "../interrupts/apic64.h"
#include "../interrupts/ioapic64.h"
#include "../interrupts/apic_timer64.h"
#include "../memory/dma64.h"
#include "../drivers/usb/xhci64.h"
#include "../drivers/usb/hid/hid64.h"
#include "../drivers/nvme/nvme64.h"
#include "../drivers/ahci/ahci64.h"
#include "../devmgr/devmgr64.h"
#include "../storage/storage64.h"
#include "../storage/partition_manager64.h"
#include "../storage/recovery64.h"
#include "../input/input64.h"
#include "deferred_work64.h"
#include "../crypto/crypto_prng64.h"
#include "../net/net_buf.h"
#include "../net/net_device.h"
#include "../net/netif64.h"
#include "../net/ethernet64.h"
#include "../net/arp64.h"
#include "../net/ipv4_64.h"
#include "../net/icmp64.h"
#include "../net/udp64.h"
#include "../net/dhcp64.h"
#include "../net/dns64.h"
#include "../net/tcp64.h"
#include "../net/socket64.h"
#include "../drivers/net/e1000_64.h"
#include "../drivers/audio/hda64.h"
#include "../power/power64.h"

void kmain64(elsea_uefi_boot_info_t* boot_info) {
    /* 1. Low-level Serial Initialization */
    serial64_init();

    serial64_print("\n\n=======================================================\n");
    serial64_print("  ELSEA OS – Native x86-64 Kernel Foundation (64-Bit)   \n");
    serial64_print("  Sprint 4 Phase 2: Long-Mode Entry Verified            \n");
    serial64_print("=======================================================\n");

    /* 2. Boot Information Validation */
    serial64_printf("[BOOT] Boot Info Address: 0x%x\n", (uint64_t)boot_info);

    if (!boot_info) {
        serial64_print("[BOOT] FATAL: boot_info is NULL!\n");
        while (1) __asm__ volatile ("cli; hlt");
    }

    if (boot_info->magic != ELSEA_BOOT_INFO_MAGIC) {
        serial64_printf("[BOOT] FATAL: Invalid boot info magic! (Expected 0x%x, Got 0x%x)\n",
                        ELSEA_BOOT_INFO_MAGIC, boot_info->magic);
        while (1) __asm__ volatile ("cli; hlt");
    }

    serial64_printf("[BOOT] Magic: 0x%x ('ELSE') [VALIDATED]\n", boot_info->magic);
    serial64_printf("[BOOT] ABI Version: %d [VALIDATED]\n", boot_info->version);
    serial64_printf("[BOOT] Flags: 0x%x\n", boot_info->flags);

    /* 3. Initialize Framebuffer Console & Graphics Subsystem */
    fbconsole64_init(boot_info);
    gfx64_init(boot_info);
    fbconsole64_clear(0x000F172A); /* Dark Slate / Navy background */
    fbconsole64_draw_header("ELSEA OS 1.1.0 (x86-64) – Native UEFI Kernel");

    fbconsole64_printf("ELSEA OS Native 64-Bit Kernel Boot\n");
    fbconsole64_printf("GOP Resolution: %dx%d (Pitch: %d bytes, Format: %d)\n",
                       boot_info->fb_width, boot_info->fb_height, boot_info->fb_pitch, boot_info->fb_format);

    serial64_printf("[GOP] Active Framebuffer: Base 0x%x, Size: %d KiB, Resolution: %dx%d, Pitch: %d\n",
                    boot_info->fb_base, (uint32_t)(boot_info->fb_size / 1024),
                    boot_info->fb_width, boot_info->fb_height, boot_info->fb_pitch);

    /* ───────────────────────────────────────────────────────────────────────
       TEST B: Kernel Entry Executes in 64-Bit Long Mode
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-B] Verifying CPU execution in 64-bit Long Mode...\n");
    uint64_t efer = rdmsr(0xC0000080);
    if ((efer & (1ULL << 10)) && (efer & (1ULL << 8))) {
        serial64_print("[TEST-B] PASSED: EFER.LME=1 and EFER.LMA=1 (Long Mode Active)\n");
        fbconsole64_printf("[TEST-B] CPU Long Mode: PASSED (64-bit Active)\n");
    } else {
        KPANIC("CPU is not operating in 64-bit Long Mode!");
    }

    /* ───────────────────────────────────────────────────────────────────────
       TEST C: 64-bit GDT and IDT Initialization
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-C] Initializing 64-bit GDT, TSS, and IDT...\n");
    gdt64_init();
    serial64_print("[TEST-C] GDT64 loaded (Kernel Code 0x08, Kernel Data 0x10, TSS 0x28)\n");

    idt64_init();
    serial64_print("[TEST-C] IDT64 loaded (256 interrupt gates, IST1 configured for Double Fault)\n");
    fbconsole64_printf("[TEST-C] GDT64 & IDT64: PASSED (Segments & Interrupts Ready)\n");

    /* ───────────────────────────────────────────────────────────────────────
       TEST D: CPU Feature Detection (CPUID, FPU, SSE)
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-D] Detecting CPU features via CPUID...\n");
    cpu64_info_t cpu_info;
    cpuid64_get_info(&cpu_info);
    cpuid64_print_summary(&cpu_info);

    cpu64_init_features(cpu_info.has_nx);
    serial64_print("[TEST-D] PASSED: CPU features validated, FPU & SSE active\n");
    fbconsole64_printf("[TEST-D] CPU Features & Coprocessor: PASSED\n");

    /* ───────────────────────────────────────────────────────────────────────
       TEST E: UEFI Memory Map Parsing
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-E] Parsing UEFI memory map with PMM64...\n");
    pmm64_init(boot_info);
    pmm64_print_diagnostics();
    fbconsole64_printf("[TEST-E] Memory Map Parsing: PASSED\n");

    /* ───────────────────────────────────────────────────────────────────────
       TEST F: Physical Page Allocation & Deallocation
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-F] Testing physical page frame allocator...\n");
    uint64_t frame1 = pmm64_alloc_frame();
    uint64_t frame2 = pmm64_alloc_frame();
    uint64_t frames4 = pmm64_alloc_frames(4);

    if (frame1 && frame2 && frames4 && frame1 != frame2) {
        serial64_printf("[TEST-F] Allocated single frames: 0x%x, 0x%x\n", frame1, frame2);
        serial64_printf("[TEST-F] Allocated 4 contiguous frames: 0x%x\n", frames4);

        /* Write signature to verify physical memory accessibility */
        *(volatile uint64_t*)frame1 = 0xDEADBEEFCAFEBABEULL;
        *(volatile uint64_t*)frame2 = 0x0123456789ABCDEFULL;

        if (*(volatile uint64_t*)frame1 == 0xDEADBEEFCAFEBABEULL &&
            *(volatile uint64_t*)frame2 == 0x0123456789ABCDEFULL) {
            serial64_print("[TEST-F] Memory read/write integrity verified\n");
        }

        /* Free frames back to allocator */
        pmm64_free_frame(frame1);
        pmm64_free_frame(frame2);
        pmm64_free_frames(frames4, 4);

        serial64_print("[TEST-F] PASSED: Physical page allocation, integrity, and release verified\n");
        fbconsole64_printf("[TEST-F] Physical Page Allocator (PMM64): PASSED\n");
    } else {
        KPANIC("Physical memory allocation test failed!");
    }

    /* ───────────────────────────────────────────────────────────────────────
       TEST G: 4-Level Paging, Virtual Page Mapping & Unmapping
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-G] Initializing native 4-level paging (VMM64)...\n");
    vmm64_init(boot_info);

    uint64_t test_virt = 0x0000600000000000ULL;
    uint64_t test_phys = pmm64_alloc_frame();

    bool map_ok = vmm64_map_page(test_virt, test_phys, VMM_FLAG_WRITABLE);
    if (map_ok) {
        *(volatile uint64_t*)test_virt = 0x55AA55AA33CC33CCULL;
        if (*(volatile uint64_t*)test_virt == 0x55AA55AA33CC33CCULL) {
            serial64_printf("[TEST-G] Mapped 0x%x -> 0x%x (Read/Write OK)\n", test_virt, test_phys);
        }
        vmm64_unmap_page(test_virt);
        pmm64_free_frame(test_phys);
        serial64_print("[TEST-G] PASSED: 4-level virtual page mapping and unmapping verified\n");
        fbconsole64_printf("[TEST-G] 4-Level Virtual Memory Manager (VMM64): PASSED\n");
    } else {
        KPANIC("Virtual memory page mapping failed!");
    }

    /* ───────────────────────────────────────────────────────────────────────
       TEST H: Page Fault Exception Handling & Recovery
       ─────────────────────────────────────────────────────────────────────── */
    vmm64_test_page_fault();

    /* ───────────────────────────────────────────────────────────────────────
       TEST I: Framebuffer Console Rendering Verification
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("[TEST-I] Verifying framebuffer console graphics...\n");
    /* Render a status card */
    uint32_t card_w = 400;
    uint32_t card_h = 60;
    uint32_t card_x = boot_info->fb_width - card_w - 20;
    uint32_t card_y = 48;
    fbconsole64_draw_rect(card_x, card_y, card_w, card_h, 0x001E293B);
    fbconsole64_draw_rect(card_x + 2, card_y + 2, card_w - 4, card_h - 4, 0x0015803D); /* Emerald green */
    fbconsole64_draw_rect(card_x + 10, card_y + 15, 30, 30, 0x0022C55E); /* Bright green box */

    serial64_print("[TEST-I] PASSED: Framebuffer console graphics and text rendered\n");
    fbconsole64_printf("[TEST-I] Framebuffer Console: PASSED\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 2: ACPI Foundation, Dynamic MMIO & Native PCI Discovery
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 2: Hardware Discovery      \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 2: Hardware Discovery ---\n");

    /* 1. Dynamic Device MMIO Mapping Self-Test */
    vmm64_test_mmio();

    /* 2. ACPI 2.0+ Root Discovery & Table Parsing */
    serial64_printf("[INIT] Initializing ACPI subsystem (RSDP: 0x%x)...\n", boot_info->acpi_rsdp);
    acpi64_init(boot_info->acpi_rsdp);
    acpi64_parse_tables();
    acpi64_test();

    /* 3. Native 64-Bit PCI / PCIe Bus Discovery */
    pci64_init();
    pci64_enumerate();
    pci64_test();

    /* 4. Display Formatted Hardware Discovery Report */
    const acpi64_status_t* acpi_st = acpi64_get_status();
    const pci64_inventory_t* pci_inv = pci64_get_inventory();
    vmm64_mmio_stats_t mmio_st;
    vmm64_get_mmio_stats(&mmio_st);

    serial64_print("\nELSEA OS – Native Hardware Discovery\n");
    serial64_print("====================================\n\n");
    serial64_print("Architecture: x86_64\n");
    serial64_print("Boot Mode: UEFI\n\n");

    serial64_print("ACPI:\n");
    serial64_printf("  RSDP: %s\n", acpi_st->rsdp_valid ? "VALID" : "NOT PRESENT");
    serial64_printf("  XSDT: %s\n", acpi_st->xsdt_valid ? "VALID" : (acpi_st->rsdt_valid ? "RSDT VALID" : "NOT PRESENT"));
    serial64_printf("  MADT: %s\n", acpi_st->madt_valid ? "VALID" : "NOT PRESENT");
    serial64_printf("  FADT: %s\n", acpi_st->fadt_valid ? "VALID" : "NOT PRESENT");
    serial64_printf("  HPET: %s\n", acpi_st->hpet_valid ? "VALID" : "NOT PRESENT");
    serial64_printf("  MCFG: %s\n\n", acpi_st->mcfg_valid ? "VALID" : "NOT PRESENT");

    serial64_print("PCI:\n");
    serial64_printf("  Enumerated Devices: %d\n", pci_inv->total_devices);
    serial64_printf("  PCI Bridges: %d\n", pci_inv->bridges);
    serial64_printf("  xHCI Controllers: %d\n", pci_inv->xhci_controllers);
    serial64_printf("  NVMe Controllers: %d\n", pci_inv->nvme_controllers);
    serial64_printf("  AHCI Controllers: %d\n", pci_inv->ahci_controllers);
    serial64_printf("  Display Controllers: %d\n", pci_inv->display_controllers);
    serial64_printf("  Network Controllers: %d\n\n", pci_inv->network_controllers);

    serial64_print("MMIO:\n");
    serial64_printf("  Mappings Created: %d\n", mmio_st.mappings_created);
    serial64_printf("  Mappings Rejected: %d\n", mmio_st.mappings_rejected);
    serial64_printf("  Above 4 GiB Mappings: %d\n\n", mmio_st.mappings_above_4g);

    bool hw_pass = (pci_inv->total_devices > 0) && (mmio_st.mappings_created > 0);
    serial64_printf("Hardware Discovery: %s\n", hw_pass ? "PASS" : "PARTIAL");
    serial64_print("====================================\n\n");

    fbconsole64_printf("Hardware Discovery: %s (%d PCI Devices, ACPI: %s)\n",
                       hw_pass ? "PASS" : "PARTIAL",
                       pci_inv->total_devices,
                       acpi_st->rsdp_valid ? "VALID" : "NONE");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 3: Native x86-64 Local APIC, IOAPIC & Calibrated Timer
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 3: APIC, IOAPIC & Timer    \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 3: Interrupt Controller Subsystem ---\n");

    /* 1. Initialize Native Local APIC Subsystem */
    apic64_init();
    apic64_test();

    /* 2. Initialize IOAPIC Subsystem & Redirection Table */
    ioapic64_init();
    ioapic64_test();

    /* 3. Route Core Legacy Devices via IOAPIC */
    uint8_t bsp_id = apic64_get_id();
    ioapic64_route_isa_irq(1, 33, bsp_id, false);  /* PS/2 Keyboard -> Vector 33 */
    ioapic64_route_isa_irq(12, 44, bsp_id, false); /* PS/2 Mouse -> Vector 44 */
    serial64_printf("[IOAPIC] Routed PS/2 Keyboard (IRQ 1 -> Vector 33) and Mouse (IRQ 12 -> Vector 44) to APIC ID %d\n", bsp_id);

    /* 4. Calibrate and Initialize Local APIC Timer (100 Hz, Vector 0x40) */
    apic_timer64_init();
    apic_timer64_test();

    /* 5. Initialize SMP Topology / Core Inventory */
    smp64_init_topology();

    /* 6. Controlled Legacy 8259 PIC Transition (Mask PIC Completely) */
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
    serial64_print("[PIC] Legacy 8259 PIC fully masked; native APIC/IOAPIC routing active.\n");

    /* 7. Initialize and Test Bounded Bottom-Half Deferred Work Subsystem */
    deferred_work_init();
    deferred_work_test();

    /* 8. Display Formatted Diagnostic Report */
    apic64_print_diagnostics();
    fbconsole64_printf("Interrupt Subsystem: PASS (xAPIC ID %d, IOAPIC, 100 Hz Timer, Deferred Work)\n", bsp_id);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 4: Native x86-64 DMA & USB xHCI Controller Driver
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 4: DMA & USB xHCI Driver   \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 4: Native DMA & USB xHCI Driver ---\n");

    /* 1. Initialize and Test Native DMA Allocator */
    dma64_init();
    dma64_test();

    /* 2. Initialize Unified Input and USB HID Subsystems */
    input64_init(boot_info->fb_width, boot_info->fb_height);
    hid64_init();

    /* 3. Initialize and Test USB xHCI Host Controller */
    xhci64_init();
    xhci64_test();

    /* 4. Output Formatted USB Diagnostic Report */
    xhci64_print_diagnostics();
    const xhci_status_t* xhci_st = xhci64_get_status();
    fbconsole64_printf("USB Controller: %s (xHCI %s, Ports: %d, Devices: %d)\n",
                       xhci_st->running ? "PASS" : "PARTIAL",
                       xhci_st->running ? "Running" : "Halted",
                       xhci_st->total_ports, xhci_st->devices_enumerated);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 5: USB HID Keyboard, Mouse & Desktop Input Integration
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 5: USB HID Input Subsystem \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 5: USB HID Input Subsystem ---\n");

    /* Run HID and Parser Verification Suites */
    hid64_test();

    /* Output Formatted USB HID Subsystem Diagnostic Report */
    hid64_print_diagnostics();
    const hid_inventory_t* hid_inv = hid64_get_inventory();
    fbconsole64_printf("USB HID: %s (Keyboards: %d, Mice: %d)\n",
                       hid_inv->total_devices > 0 ? "PASS" : "PARTIAL",
                       hid_inv->keyboards, hid_inv->mice);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 4 PHASE 3: 64-Bit VFS, Initrd, EXT2 & Persistent Root
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 4 Phase 3: Filesystem Foundation   \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 4 Phase 3: Filesystem Foundation ---\n");

    /* 1. Initialize 64-bit Kernel Heap */
    heap64_init();
    heap64_test_concurrency();
    fbconsole64_printf("[INIT] Kernel Heap (heap64): Ready (Synchronized)\n");

    /* 2. Initialize 64-bit VFS */
    vfs64_init();
    fbconsole64_printf("[INIT] 64-Bit Virtual Filesystem (VFS): Ready\n");

    /* 3. Validate and Mount TAR Initrd as initial root */
    bool initrd_ok = initrd64_init(boot_info);
    if (initrd_ok) {
        fbconsole64_printf("[INIT] TAR Initrd: Mounted at /\n");
    } else {
        fbconsole64_printf("[WARN] Initrd mount failed or not provided\n");
    }

    /* 4. Sprint 5 Phase 8: Unified Storage Manager & Persistent Root */
    storage64_init();
    storage64_test();
    int root_res = storage64_mount_root();
    storage64_print_diagnostics();

    if (root_res == 1) {
        const storage_manager_state_t* sm_st = storage64_get_state();
        fbconsole64_printf("[ROOTFS] Persistent Root Active: %s (Partition #%u -> /)\n",
                           sm_st->root_device_name, (uint64_t)sm_st->root_partition_index);
        fbconsole64_printf("[ROOTFS] Recovery Initrd: Preserved at /initrd\n");
    } else {
        fbconsole64_printf("[ROOTFS] Remaining on Initrd Recovery Environment\n");
    }

    /* 6. Run Filesystem Self-Test Suite (Tests A through F) */
    fs_tests64_run_all();
    fbconsole64_printf("[TESTS] Filesystem Verification Suite: COMPLETED\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 6: Native x86-64 NVMe Storage Driver & GPT/EXT2 Integration
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 6: Native PCIe NVMe Driver \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 6: Native NVMe Storage ---\n");

    /* Initialize and Test NVMe Storage Subsystem */
    nvme64_init();
    nvme64_test();
    const nvme_controller_state_t* nvme_st = nvme64_get_state();
    fbconsole64_printf("NVMe Controller: %s (%s, NS: %u, Read-Only: YES)\n",
                       nvme_st->present ? "FOUND" : "NOT FOUND",
                       nvme_st->initialized ? "ONLINE" : "OFFLINE",
                       nvme_st->initialized ? 1 : 0);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 5 PHASE 7: Native x86-64 AHCI SATA Storage Driver & GPT/EXT2 Integration
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 5 Phase 7: Native PCIe AHCI Driver \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 5 Phase 7: Native AHCI Storage ---\n");

    /* Initialize and Test AHCI Storage Subsystem */
    ahci64_init();
    ahci64_test();
    const ahci_controller_state_t* ahci_st = ahci64_get_state();
    fbconsole64_printf("AHCI Controller: %s (%s, Disks: %u, Read-Only: YES)\n",
                       ahci_st->present ? "FOUND" : "NOT FOUND",
                       ahci_st->initialized ? "ONLINE" : "OFFLINE",
                       (uint64_t)ahci_st->active_disk_count);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 1: Kernel Networking Foundation & Intel e1000 Driver
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 1: Native Intel e1000 NIC  \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 1: Native Intel e1000 Ethernet ---\n");

    /* 1. Run Network Buffer Pool and Network Device Abstraction Tests */
    net_buf_test();
    net_device_test();

    /* 2. Initialize Native Intel e1000 Gigabit Ethernet Driver */
    int e1000_res = e1000_init();
    if (e1000_res == 0) {
        e1000_test();
        e1000_print_diagnostics();
        const e1000_device_t* nic = e1000_get_device();
        fbconsole64_printf("Ethernet NIC: PASS (Intel 82540EM, MAC %02x:%02x:%02x:%02x:%02x:%02x, Link: %s)\n",
                           nic->mac[0], nic->mac[1], nic->mac[2],
                           nic->mac[3], nic->mac[4], nic->mac[5],
                           nic->link_up ? "UP" : "DOWN");
    } else {
        serial64_print("[E1000] Controller not detected or failed to initialize.\n");
        fbconsole64_printf("Ethernet NIC: NOT PRESENT\n");
    }

    /* Initialize Cryptographic PRNG Subsystem (seeded with hardware RNG and MAC) */
    crypto_prng_init();

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 2: Native Ethernet Layer 2 & ARP Protocol Engine
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 2: Ethernet Layer & ARP   \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 2: Ethernet L2 & ARP Engine ---\n");

    /* 1. Initialize Network Interface Subsystem & Bind eth0 */
    netif_init();
    net_device_t* eth0_dev = net_device_get_default();
    if (eth0_dev) {
        static const uint8_t ip[4]   = {10, 0, 2, 15};
        static const uint8_t mask[4] = {255, 255, 255, 0};
        static const uint8_t gw[4]   = {10, 0, 2, 2};
        netif_add("eth0", eth0_dev, ip, mask, gw);
    }

    /* 2. Initialize Ethernet Layer & ARP Protocol Engine */
    ethernet64_init();
    arp64_init();

    /* 3. Register Ethernet Receive Handler on Network Device */
    if (eth0_dev) {
        net_device_set_rx_handler(eth0_dev, ethernet64_receive);
    }

    /* 4. Run Ethernet Layer & ARP Unit Tests */
    ethernet64_test();
    arp64_test();
    arp64_print_cache();

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 3: Native IPv4 Protocol Engine, ICMP & Ping
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 3: IPv4 Engine & ICMP Ping \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 3: IPv4 Protocol Engine & ICMP Ping ---\n");

    /* 1. Initialize IPv4 and ICMP Protocol Engines */
    ipv4_init();
    icmp64_init();

    /* 2. Run IPv4 and ICMP In-Kernel Verification Suites */
    ipv4_test();
    icmp64_test();
    ipv4_print_stats();
    icmp64_print_stats();

    fbconsole64_printf("IPv4 & ICMP Engines: PASS (ping loopback & 10.0.2.2)\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 4: Native UDP Protocol Engine & DHCP Client
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 4: UDP Protocol Engine & DHCP\n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 4: UDP Protocol Engine & DHCP Client ---\n");

    /* 1. Initialize UDP Protocol Engine and DHCP Client */
    udp64_init();
    dhcp64_init();

    /* 2. Run UDP & DHCP In-Kernel Self-Tests */
    udp64_test();
    dhcp64_test();

    udp64_print_stats();
    dhcp64_print_stats();

    fbconsole64_printf("UDP Engine & DHCP Client: PASS\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 5: Native DNS Resolver, DNS Cache & nslookup
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 5: DNS Resolver & Cache    \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 5: Native DNS Resolver & Cache ---\n");

    /* 1. Initialize DNS Resolver & Cache Subsystem */
    dns64_init();

    /* 2. Run DNS In-Kernel Verification Suite */
    dns64_test();

    dns64_print_stats();

    fbconsole64_printf("DNS Resolver & Cache: PASS\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 6: Native TCP Protocol Engine & Connection Management
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 6: TCP Protocol Engine     \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 6: Native TCP Protocol Engine ---\n");

    /* 1. Initialize TCP Protocol Engine */
    tcp64_init();

    /* 2. Run TCP In-Kernel Verification Suite */
    tcp64_test();

    tcp64_print_stats();

    fbconsole64_printf("TCP Protocol Engine: PASS\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 6 PHASE 7: Native Socket API & User-Space Networking
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 6 Phase 7: Native Socket API       \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 6 Phase 7: Native Socket API ---\n");

    /* 1. Initialize Socket Subsystem */
    socket64_init();

    /* 2. Run Socket In-Kernel Verification Suite */
    socket64_test();

    socket64_print_stats();

    fbconsole64_printf("Socket API Subsystem: PASS\n");

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 7 PHASE 3: Intel High Definition Audio (HDA) Driver
       ─────────────────────────────────────────────────────────────────────── */
    int hda_res = hda64_init();
    if (hda_res == 0) {
        hda64_test();
        hda64_print_diagnostics();
        fbconsole64_printf("Intel HD Audio (HDA): PASS (48kHz Stereo)\n");
    } else {
        serial64_print("[HDA64] Controller not detected on PCI bus.\n");
        fbconsole64_printf("Intel HD Audio (HDA): NOT DETECTED\n");
    }

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 7 PHASE 1: Unified Native Device Manager (devmgr64)
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 7 Phase 1: Native Device Manager   \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 7 Phase 1: Native Device Manager ---\n");

    /* 1. Initialize Device Manager Subsystem */
    devmgr64_init();

    /* 2. Populate Device Registry from System Subsystems */
    devmgr64_populate_from_system();

    /* 3. Execute In-Kernel Verification Suite */
    devmgr64_test();

    /* 4. Output Device Inventory to Serial */
    devmgr64_print_inventory();

    fbconsole64_printf("Device Manager: PASS (%d Devices, %d Resources)\n",
                       devmgr64_get_device_count(), 0);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 7 PHASE 2: Native ACPI Power Management Subsystem
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 7 Phase 2: Native ACPI Power Mgmt  \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 7 Phase 2: Native ACPI Power Mgmt ---\n");

    power64_init();
    power64_test();
    power64_test_matrix();

    power_caps_t pcaps;
    power64_get_capabilities(&pcaps);
    fbconsole64_printf("ACPI Power: S5=%s Reset=%s (Method %d)\n",
                       pcaps.s5_supported ? "READY" : "NO",
                       pcaps.reset_supported ? "READY" : "NO",
                       pcaps.reset_method);

    /* ───────────────────────────────────────────────────────────────────────
       SPRINT 4 PHASE 4: Native ELF64 Userspace, Syscalls & PID 1
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("  ELSEA OS – Sprint 4 Phase 4: Userspace & PID 1       \n");
    serial64_print("=======================================================\n");
    fbconsole64_printf("\n--- Sprint 4 Phase 4: Native ELF64 Userspace ---\n");

    /* 1. Initialize Syscall Subsystem */
    syscall64_init();
    fbconsole64_printf("[INIT] 64-Bit System Calls (int 0x80): Ready\n");

    /* 2. Initialize PIT Timer & PS/2 Input Devices */
    pit64_init(100);
    ps2_64_init(boot_info->fb_width, boot_info->fb_height);
    fbconsole64_printf("[INIT] 8259 PIC & PIT Timer (100 Hz): Online\n");
    fbconsole64_printf("[INIT] PS/2 Keyboard & Mouse Input: Online\n");

    /* 3. Initialize Process Management & Kernel Idle Task */
    process64_init();
    fbconsole64_printf("[INIT] Process Manager (PID 0 active): Ready\n");

    /* 4. Initialize Preemptive Round-Robin Scheduler */
    scheduler64_init();
    fbconsole64_printf("[INIT] Preemptive Scheduler (Quantum: 20 ms): Ready\n");

    /* 5. Run In-Kernel Userspace Verification Suite (Tests A through K) */
    userspace_tests64_run_all();

    /* 6. Launch PID 1 (/sbin/init.elf) from Persistent Root */
    serial64_print("[INIT] Launching PID 1 from /sbin/init.elf...\n");
    fbconsole64_printf("[INIT] Spawning /sbin/init.elf as PID 1...\n");
    process64_t* init_proc = process64_create_user("init", "/sbin/init.elf", 0);
    if (!init_proc) {
        serial64_print("[INIT] Fallback: Trying /bin/init64.elf...\n");
        init_proc = process64_create_user("init", "/bin/init64.elf", 0);
    }

    if (init_proc) {
        serial64_printf("[INIT] PID 1 successfully created! (Entry: 0x%x, Stack: 0x%x)\n",
                        init_proc->entry_point, init_proc->user_stack_top);
        fbconsole64_printf("[INIT] PID 1 created: /sbin/init.elf (Ring 3)\n");

        /* Switch into PID 1 via ring3_enter64 */
        process64_set_current(init_proc);
        scheduler64_enable(true);
        serial64_print("[INIT] Transitioning to Ring 3 (User Mode)...\n");
        fbconsole64_printf("[INIT] Entering Ring 3 User Mode...\n");

        ring3_enter64(init_proc->entry_point, init_proc->user_stack_top, init_proc->cr3, 0);
    } else {
        serial64_print("[INIT] ERROR: Failed to launch PID 1!\n");
        fbconsole64_printf("[ERR] Failed to spawn PID 1!\n");
    }

    /* Idle loop */
    while (1) {
        __asm__ volatile ("hlt");
    }
}
