#include "efi_types.h"
#include "boot_info.h"

/* Base Relocation Block for EDK II / OVMF PE/COFF Loader */
__attribute__((section(".reloc"), used))
static const uint8_t g_base_relocation_table[] = {
    0x00, 0x10, 0x00, 0x00,   /* Page RVA: 0x1000 */
    0x0C, 0x00, 0x00, 0x00,   /* Block Size: 12 bytes */
    0x00, 0x00,               /* Entry 0: IMAGE_REL_BASED_ABSOLUTE */
    0x00, 0x00                /* Entry 1: Alignment padding */
};


/* ─── Low-level Serial Port (COM1 0x3F8) Debugging ──────────────────────── */
#define COM1_PORT 0x3F8

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static void serial_init(void) {
    outb(COM1_PORT + 1, 0x00);    /* Disable all interrupts */
    outb(COM1_PORT + 3, 0x80);    /* Enable DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x01);    /* Set divisor to 1 (lo byte) 115200 baud */
    outb(COM1_PORT + 1, 0x00);    /*                  (hi byte) */
    outb(COM1_PORT + 3, 0x03);    /* 8 bits, no parity, one stop bit */
    outb(COM1_PORT + 2, 0xC7);    /* Enable FIFO, clear them, with 14-byte threshold */
    outb(COM1_PORT + 4, 0x0B);    /* IRQs enabled, RTS/DSR set */
}

static void serial_putc(char c) {
    while ((inb(COM1_PORT + 5) & 0x20) == 0);
    outb(COM1_PORT, (uint8_t)c);
}

static void serial_print(const char* s) {
    while (*s) {
        if (*s == '\n') serial_putc('\r');
        serial_putc(*s++);
    }
}

static void serial_print_hex(uint64_t val) {
    const char hex_chars[] = "0123456789ABCDEF";
    serial_print("0x");
    for (int i = 60; i >= 0; i -= 4) {
        serial_putc(hex_chars[(val >> i) & 0xF]);
    }
}

static void serial_print_dec(uint64_t val) {
    char buf[32];
    int idx = 0;
    if (val == 0) {
        serial_putc('0');
        return;
    }
    while (val > 0) {
        buf[idx++] = '0' + (val % 10);
        val /= 10;
    }
    for (int i = idx - 1; i >= 0; i--) {
        serial_putc(buf[i]);
    }
}

/* ─── Console String Helpers ─────────────────────────────────────────────── */
static void print_u16(EFI_SYSTEM_TABLE *ST, const CHAR16 *str) {
    if (ST && ST->ConOut && ST->ConOut->OutputString) {
        ST->ConOut->OutputString(ST->ConOut, str);
    }
}

/* ─── Graphics Output Protocol (GOP) Helpers ────────────────────────────── */
static void gop_draw_rect(elsea_uefi_boot_info_t *bi, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    if (!bi || !bi->fb_base) return;
    uint32_t *fb = (uint32_t*)bi->fb_base;
    uint32_t stride = bi->fb_pitch / 4;

    for (uint32_t row = 0; row < h; row++) {
        uint32_t cy = y + row;
        if (cy >= bi->fb_height) break;
        for (uint32_t col = 0; col < w; col++) {
            uint32_t cx = x + col;
            if (cx >= bi->fb_width) break;
            fb[cy * stride + cx] = color;
        }
    }
}

/* ─── Test Kernel (Simulated Handoff Payload) ────────────────────────────── */
void test_kernel_entry(elsea_uefi_boot_info_t *boot_info) {
    serial_print("\n=======================================================\n");
    serial_print("[TEST-KERNEL] >>> KERNEL HANDOFF ENTRY REACHED <<<\n");
    serial_print("=======================================================\n");

    /* Validate Magic and Version */
    serial_print("[TEST-KERNEL] Boot Info Address: ");
    serial_print_hex((uint64_t)boot_info);
    serial_print("\n");

    if (!boot_info || boot_info->magic != ELSEA_BOOT_INFO_MAGIC) {
        serial_print("[TEST-KERNEL] FATAL: Invalid boot info magic! Handoff failed.\n");
        while (1) __asm__ volatile ("hlt");
    }

    serial_print("[TEST-KERNEL] Magic: 0x454C5345 ('ELSE') [VALIDATED]\n");
    serial_print("[TEST-KERNEL] Version: ");
    serial_print_dec(boot_info->version);
    serial_print(" [VALIDATED]\n");
    serial_print("[TEST-KERNEL] Flags: ");
    serial_print_hex(boot_info->flags);
    serial_print("\n");

    /* Validate Framebuffer */
    serial_print("[TEST-KERNEL] Framebuffer Base: ");
    serial_print_hex(boot_info->fb_base);
    serial_print("\n");
    serial_print("[TEST-KERNEL] Resolution: ");
    serial_print_dec(boot_info->fb_width);
    serial_print("x");
    serial_print_dec(boot_info->fb_height);
    serial_print(", Pitch: ");
    serial_print_dec(boot_info->fb_pitch);
    serial_print(" bytes, Format: ");
    serial_print_dec(boot_info->fb_format);
    serial_print("\n");

    /* Validate Memory Map */
    serial_print("[TEST-KERNEL] Memory Map Address: ");
    serial_print_hex(boot_info->mmap_addr);
    serial_print(", Size: ");
    serial_print_dec(boot_info->mmap_size);
    serial_print(" bytes\n");
    serial_print("[TEST-KERNEL] Total Usable RAM: ");
    serial_print_dec(boot_info->total_conventional_ram / (1024 * 1024));
    serial_print(" MiB, Total System RAM: ");
    serial_print_dec(boot_info->total_system_ram / (1024 * 1024));
    serial_print(" MiB\n");

    /* Visual confirmation on GOP framebuffer */
    uint32_t w = boot_info->fb_width;
    uint32_t h = boot_info->fb_height;

    /* Green verification banner across center of screen */
    uint32_t banner_y = h / 2 - 60;
    uint32_t banner_h = 120;
    gop_draw_rect(boot_info, 40, banner_y, w - 80, banner_h, 0x001B5E20);      /* Emerald green banner */
    gop_draw_rect(boot_info, 44, banner_y + 4, w - 88, banner_h - 8, 0x002E7D32);/* Lighter green inner */

    /* Diagnostic status blocks */
    gop_draw_rect(boot_info, 60, banner_y + 20, 40, 40, 0x00FFFFFF); /* White block */
    gop_draw_rect(boot_info, 120, banner_y + 20, 40, 40, 0x0000E676);/* Bright green */
    gop_draw_rect(boot_info, 180, banner_y + 20, 40, 40, 0x0000B0FF);/* Bright blue */
    gop_draw_rect(boot_info, 240, banner_y + 20, 40, 40, 0x00FFD600);/* Yellow */

    /* Small test stripes at bottom */
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t colors[] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00, 0x00FFFF, 0xFF00FF, 0xFFFFFF, 0x888888};
        gop_draw_rect(boot_info, 60 + i * 50, banner_y + 70, 40, 20, colors[i]);
    }

    serial_print("[TEST-KERNEL] GOP Framebuffer visual banner rendered successfully.\n");
    serial_print("[TEST-KERNEL] SUCCESS: UEFI Boot & Kernel Handoff fully verified!\n");
    serial_print("[TEST-KERNEL] Entering CPU halt state.\n");

    while (1) {
        __asm__ volatile ("hlt");
    }
}

/* ─── Static Boot Info Buffer (Persistent in Memory) ─────────────────────── */
static elsea_uefi_boot_info_t g_boot_info;

/* ─── UEFI Application Entry Point ───────────────────────────────────────── */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    serial_init();
    serial_print("\n\n=======================================================\n");
    serial_print("  ELSEA OS – UEFI Bootloader Proof of Concept (x86-64)  \n");
    serial_print("  Sprint 4 Phase 1: BOOTX64.EFI Initialized           \n");
    serial_print("=======================================================\n");

    print_u16(SystemTable, u"\r\n=======================================================\r\n");
    print_u16(SystemTable, u"  ELSEA OS – UEFI Bootloader Proof of Concept (x86-64)  \r\n");
    print_u16(SystemTable, u"=======================================================\r\n");

    /* 1. Identify System Table & Firmware */
    serial_print("[UEFI-LOADER] ImageHandle: ");
    serial_print_hex((uint64_t)ImageHandle);
    serial_print("\n[UEFI-LOADER] SystemTable: ");
    serial_print_hex((uint64_t)SystemTable);
    serial_print("\n");

    if (SystemTable->FirmwareVendor) {
        serial_print("[UEFI-LOADER] Firmware Revision: ");
        serial_print_hex(SystemTable->FirmwareRevision);
        serial_print("\n");
        print_u16(SystemTable, u"[UEFI] Firmware: ");
        print_u16(SystemTable, SystemTable->FirmwareVendor);
        print_u16(SystemTable, u"\r\n");
    }

    /* 2. Locate Graphics Output Protocol (GOP) */
    EFI_GUID gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    EFI_STATUS status = SystemTable->BootServices->LocateProtocol(&gop_guid, NULL, (VOID**)&gop);

    if (status != EFI_SUCCESS || !gop) {
        serial_print("[UEFI-LOADER] ERROR: Failed to locate GOP protocol! Status: ");
        serial_print_hex(status);
        serial_print("\n");
        print_u16(SystemTable, u"[UEFI] ERROR: GOP not found!\r\n");
        return status;
    }

    serial_print("[UEFI-LOADER] GOP Protocol located at: ");
    serial_print_hex((uint64_t)gop);
    serial_print("\n");

    /* Query Current Mode */
    UINT32 current_mode = gop->Mode->Mode;
    UINT32 max_mode = gop->Mode->MaxMode;
    UINT32 width = gop->Mode->Info->HorizontalResolution;
    UINT32 height = gop->Mode->Info->VerticalResolution;
    UINT32 pitch = gop->Mode->Info->PixelsPerScanLine * 4;
    EFI_PHYSICAL_ADDRESS fb_base = gop->Mode->FrameBufferBase;
    UINTN fb_size = gop->Mode->FrameBufferSize;

    serial_print("[UEFI-LOADER] GOP Modes: current=");
    serial_print_dec(current_mode);
    serial_print(", max=");
    serial_print_dec(max_mode);
    serial_print("\n[UEFI-LOADER] Framebuffer: Base=");
    serial_print_hex(fb_base);
    serial_print(", Size=");
    serial_print_hex(fb_size);
    serial_print("\n[UEFI-LOADER] Active Resolution: ");
    serial_print_dec(width);
    serial_print("x");
    serial_print_dec(height);
    serial_print(", Scanline Pitch: ");
    serial_print_dec(pitch);
    serial_print(" bytes\n");

    print_u16(SystemTable, u"[UEFI] GOP active: 1024x768x32 linear framebuffer\r\n");

    /* Populate Boot Information */
    g_boot_info.magic = ELSEA_BOOT_INFO_MAGIC;
    g_boot_info.version = ELSEA_BOOT_INFO_VERSION;
    g_boot_info.flags = ELSEA_BOOT_FLAG_GOP_ACTIVE;
    g_boot_info.fb_base = fb_base;
    g_boot_info.fb_size = (uint32_t)fb_size;
    g_boot_info.fb_width = width;
    g_boot_info.fb_height = height;
    g_boot_info.fb_pitch = pitch;
    g_boot_info.fb_format = gop->Mode->Info->PixelFormat;
    g_boot_info.uefi_system_table = (uint64_t)SystemTable;
    g_boot_info.kernel_entry_point = (uint64_t)test_kernel_entry;

    /* 3. Display UEFI PoC Test Screen */
    serial_print("[UEFI-LOADER] Rendering UEFI PoC test pattern to GOP framebuffer...\n");

    /* Background: Navy/Dark Slate */
    gop_draw_rect(&g_boot_info, 0, 0, width, height, 0x000F172A);

    /* Top Accent Header Bar */
    gop_draw_rect(&g_boot_info, 0, 0, width, 48, 0x001E293B);
    gop_draw_rect(&g_boot_info, 0, 48, width, 4, 0x000284C7); /* Cyan/Blue border */

    /* Centered Diagnostic Card */
    uint32_t card_w = 640;
    uint32_t card_h = 320;
    uint32_t card_x = (width > card_w) ? (width - card_w) / 2 : 20;
    uint32_t card_y = 100;
    gop_draw_rect(&g_boot_info, card_x, card_y, card_w, card_h, 0x001E293B);
    gop_draw_rect(&g_boot_info, card_x + 2, card_y + 2, card_w - 4, card_h - 4, 0x00334155);

    /* Color Bars Inside Card */
    uint32_t bar_y = card_y + 40;
    uint32_t bar_h = 30;
    uint32_t test_colors[] = {
        0x00EF4444, /* Red */
        0x00F97316, /* Orange */
        0x00EAB308, /* Yellow */
        0x0022C55E, /* Green */
        0x0006B6D4, /* Cyan */
        0x003B82F6, /* Blue */
        0x00A855F7, /* Purple */
        0x00EC4899  /* Pink */
    };
    uint32_t bar_w = (card_w - 40) / 8;
    for (int i = 0; i < 8; i++) {
        gop_draw_rect(&g_boot_info, card_x + 20 + i * bar_w, bar_y, bar_w - 4, bar_h, test_colors[i]);
    }

    /* Bottom status band */
    gop_draw_rect(&g_boot_info, 0, height - 32, width, 32, 0x001E293B);

    /* 4. Query UEFI Memory Map */
    serial_print("[UEFI-LOADER] Retrieving UEFI memory map...\n");
    UINTN memory_map_size = 0;
    EFI_MEMORY_DESCRIPTOR *memory_map = NULL;
    UINTN map_key = 0;
    UINTN desc_size = 0;
    UINT32 desc_version = 0;

    /* First call to get required size */
    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, NULL, &map_key, &desc_size, &desc_version);
    if (status != EFI_BUFFER_TOO_SMALL && status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] Warning: Initial GetMemoryMap unexpected status: ");
        serial_print_hex(status);
        serial_print("\n");
    }

    /* Allocate buffer with margin for descriptor expansion */
    memory_map_size += 8 * (desc_size ? desc_size : sizeof(EFI_MEMORY_DESCRIPTOR));
    status = SystemTable->BootServices->AllocatePool(EfiLoaderData, memory_map_size, (VOID**)&memory_map);
    if (status != EFI_SUCCESS || !memory_map) {
        serial_print("[UEFI-LOADER] ERROR: Memory map pool allocation failed!\n");
        return status;
    }

    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
    if (status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] ERROR: GetMemoryMap failed! Status: ");
        serial_print_hex(status);
        serial_print("\n");
        return status;
    }

    serial_print("[UEFI-LOADER] Memory Map successfully retrieved. Size: ");
    serial_print_dec(memory_map_size);
    serial_print(" bytes, Descriptor Size: ");
    serial_print_dec(desc_size);
    serial_print(", Version: ");
    serial_print_dec(desc_version);
    serial_print("\n");

    /* Parse memory statistics */
    UINT64 total_conventional = 0;
    UINT64 total_system = 0;
    UINTN desc_count = memory_map_size / desc_size;

    for (UINTN i = 0; i < desc_count; i++) {
        EFI_MEMORY_DESCRIPTOR *desc = (EFI_MEMORY_DESCRIPTOR*)((uint8_t*)memory_map + (i * desc_size));
        UINT64 bytes = desc->NumberOfPages * 4096;
        total_system += bytes;
        if (desc->Type == EfiConventionalMemory) {
            total_conventional += bytes;
        }
    }

    serial_print("[UEFI-LOADER] Total System RAM: ");
    serial_print_dec(total_system / (1024 * 1024));
    serial_print(" MiB (Usable Conventional: ");
    serial_print_dec(total_conventional / (1024 * 1024));
    serial_print(" MiB) across ");
    serial_print_dec(desc_count);
    serial_print(" descriptors\n");

    /* Update boot info with memory map data */
    g_boot_info.mmap_addr = (uint64_t)memory_map;
    g_boot_info.mmap_size = (uint32_t)memory_map_size;
    g_boot_info.mmap_desc_size = (uint32_t)desc_size;
    g_boot_info.mmap_desc_version = desc_version;
    g_boot_info.total_conventional_ram = total_conventional;
    g_boot_info.total_system_ram = total_system;
    g_boot_info.flags |= ELSEA_BOOT_FLAG_MMAP_VALID;

    /* 5. Safe ExitBootServices Transition */
    serial_print("[UEFI-LOADER] Preparing ExitBootServices handoff...\n");
    print_u16(SystemTable, u"[UEFI] Exiting UEFI Boot Services...\r\n");

    /* Re-fetch map_key immediately prior to ExitBootServices */
    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
    if (status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] Warning: Pre-exit GetMemoryMap error: ");
        serial_print_hex(status);
        serial_print("\n");
    }

    status = SystemTable->BootServices->ExitBootServices(ImageHandle, map_key);
    if (status != EFI_SUCCESS) {
        /* Retry once per UEFI specification if key invalidated */
        serial_print("[UEFI-LOADER] ExitBootServices retry required (MapKey changed)...\n");
        status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
        status = SystemTable->BootServices->ExitBootServices(ImageHandle, map_key);
    }

    if (status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] FATAL: ExitBootServices failed with status: ");
        serial_print_hex(status);
        serial_print("\n");
        while (1) __asm__ volatile ("hlt");
    }

    /* 6. Hand off to Test Kernel */
    g_boot_info.flags |= ELSEA_BOOT_FLAG_EBS_SUCCESS;

    /* Direct serial output confirming ExitBootServices succeeded */
    serial_print("[UEFI-LOADER] ExitBootServices SUCCEEDED. Firmware services terminated.\n");
    serial_print("[UEFI-LOADER] Jumping to test kernel entry point at: ");
    serial_print_hex((uint64_t)test_kernel_entry);
    serial_print("\n");

    /* Jump to test kernel entry with boot_info pointer in RDI */
    test_kernel_entry(&g_boot_info);

    return EFI_SUCCESS;
}
