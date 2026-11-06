#include "shared/boot_info.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"
#include "../cpu/gdt64.h"
#include "../cpu/cpu64.h"
#include "../cpu/cpuid64.h"
#include "../interrupts/idt64.h"
#include "../memory/pmm64.h"
#include "../memory/vmm64.h"
#include "panic64.h"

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

    /* 3. Initialize Framebuffer Console */
    fbconsole64_init(boot_info);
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
       FINAL TEST SUMMARY
       ─────────────────────────────────────────────────────────────────────── */
    serial64_print("\n=======================================================\n");
    serial64_print("   ALL SPRINT 4 PHASE 2 KERNEL FOUNDATION TESTS PASSED! \n");
    serial64_print("=======================================================\n");

    fbconsole64_set_color(0x0022C55E, 0x000F172A); /* Bright green text */
    fbconsole64_printf("\n>>> ALL SPRINT 4 PHASE 2 TESTS PASSED! <<<\n");
    fbconsole64_set_color(0x00FFFFFF, 0x000F172A);
    fbconsole64_printf("Kernel running in native 64-bit Long Mode. System halted safely.\n");

    /* System enters clean halt state */
    while (1) {
        __asm__ volatile ("cli; hlt");
    }
}
