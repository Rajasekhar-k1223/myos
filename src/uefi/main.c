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
    outb(COM1_PORT + 1, 0x00);    /* Disable interrupts */
    outb(COM1_PORT + 3, 0x80);    /* Enable DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x01);    /* Divisor 1 = 115200 baud */
    outb(COM1_PORT + 1, 0x00);
    outb(COM1_PORT + 3, 0x03);    /* 8N1 */
    outb(COM1_PORT + 2, 0xC7);    /* Enable FIFO */
    outb(COM1_PORT + 4, 0x0B);    /* RTS/DSR set */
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

static void print_u16_dec(EFI_SYSTEM_TABLE *ST, uint64_t val) {
    CHAR16 buf[32];
    int idx = 0;
    if (val == 0) {
        buf[0] = u'0';
        buf[1] = u'\0';
        print_u16(ST, buf);
        return;
    }
    CHAR16 rev[32];
    int r = 0;
    while (val > 0) {
        rev[r++] = u'0' + (val % 10);
        val /= 10;
    }
    for (int i = r - 1; i >= 0; i--) {
        buf[idx++] = rev[i];
    }
    buf[idx] = u'\0';
    print_u16(ST, buf);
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

/* ─── Static Boot Info Buffer (Persistent in Memory) ─────────────────────── */
static elsea_uefi_boot_info_t g_boot_info;

/* Kernel Entry Function Prototype */
typedef void (*kernel64_entry_t)(elsea_uefi_boot_info_t* boot_info);

static bool guid_equal(const EFI_GUID *a, const EFI_GUID *b) {
    if (!a || !b) return false;
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3)
        return false;
    for (int i = 0; i < 8; i++) {
        if (a->Data4[i] != b->Data4[i]) return false;
    }
    return true;
}

static bool validate_rsdp(const void *ptr, bool *out_is_v2) {
    const uint8_t *p = (const uint8_t*)ptr;
    if (!p) return false;

    /* Check 8-byte signature: "RSD PTR " */
    const char sig[8] = {'R','S','D',' ','P','T','R',' '};
    for (int i = 0; i < 8; i++) {
        if (p[i] != (uint8_t)sig[i]) return false;
    }

    /* Check 20-byte standard checksum (v1 fields) */
    uint8_t sum1 = 0;
    for (int i = 0; i < 20; i++) sum1 += p[i];
    if (sum1 != 0) return false;

    uint8_t rev = p[15];
    if (rev >= 2) {
        /* Check 36-byte extended checksum (v2 fields) */
        uint32_t len = *(const uint32_t*)(p + 20);
        if (len < 36) return false;
        uint8_t sum2 = 0;
        for (uint32_t i = 0; i < len; i++) sum2 += p[i];
        if (sum2 != 0) return false;
        if (out_is_v2) *out_is_v2 = true;
    } else {
        if (out_is_v2) *out_is_v2 = false;
    }
    return true;
}

/* ─── UEFI Application Entry Point ───────────────────────────────────────── */
extern const uint8_t g_embedded_kernel64_start[];
extern const uint8_t g_embedded_kernel64_end[];
extern const uint8_t g_embedded_initrd64_start[];
extern const uint8_t g_embedded_initrd64_end[];

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    serial_init();
    serial_print("\n\n=======================================================\n");
    serial_print("  ELSEA OS – UEFI Bootloader (BOOTX64.EFI)             \n");
    serial_print("  Sprint 4 Phase 3: Filesystem & Initrd Loader         \n");
    serial_print("=======================================================\n");

    print_u16(SystemTable, u"\r\n=======================================================\r\n");
    print_u16(SystemTable, u"  ELSEA OS – Native x86-64 Kernel Loader (BOOTX64.EFI) \r\n");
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

    /* Cancel UEFI Watchdog Timer */
    if (SystemTable->BootServices && SystemTable->BootServices->SetWatchdogTimer) {
        EFI_STATUS wd_status = SystemTable->BootServices->SetWatchdogTimer(0, 0x0000, 0, NULL);
        if (wd_status == EFI_SUCCESS) {
            serial_print("[UEFI-LOADER] Watchdog timer successfully cancelled (Status: EFI_SUCCESS)\n");
            print_u16(SystemTable, u"[UEFI] Watchdog timer cancelled\r\n");
        } else {
            serial_print("[UEFI-LOADER] WARNING: Failed to cancel watchdog timer! Status: ");
            serial_print_hex((uint64_t)wd_status);
            serial_print("\n");
        }
    }

    /* Discover and Validate ACPI RSDP from EFI Configuration Tables */
    EFI_GUID acpi20_guid = EFI_ACPI_20_TABLE_GUID;
    EFI_GUID acpi10_guid = EFI_ACPI_10_TABLE_GUID;
    VOID* rsdp_addr = NULL;
    bool is_acpi_v2 = false;

    if (SystemTable->ConfigurationTable && SystemTable->NumberOfTableEntries > 0) {
        /* Primary: Search for ACPI 2.0+ */
        for (UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
            if (guid_equal(&SystemTable->ConfigurationTable[i].VendorGuid, &acpi20_guid)) {
                if (validate_rsdp(SystemTable->ConfigurationTable[i].VendorTable, &is_acpi_v2)) {
                    rsdp_addr = SystemTable->ConfigurationTable[i].VendorTable;
                    break;
                }
            }
        }

        /* Fallback: Search for ACPI 1.0 */
        if (!rsdp_addr) {
            for (UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
                if (guid_equal(&SystemTable->ConfigurationTable[i].VendorGuid, &acpi10_guid)) {
                    if (validate_rsdp(SystemTable->ConfigurationTable[i].VendorTable, &is_acpi_v2)) {
                        rsdp_addr = SystemTable->ConfigurationTable[i].VendorTable;
                        break;
                    }
                }
            }
        }
    }

    if (rsdp_addr) {
        g_boot_info.acpi_rsdp = (uint64_t)rsdp_addr;
        g_boot_info.flags |= ELSEA_BOOT_FLAG_ACPI_FOUND;
        serial_print("[UEFI-LOADER] ACPI RSDP discovered at physical address: ");
        serial_print_hex((uint64_t)rsdp_addr);
        serial_print(is_acpi_v2 ? " (ACPI 2.0+ XSDT Validated)\n" : " (ACPI 1.0 RSDT Validated)\n");
        print_u16(SystemTable, u"[UEFI] ACPI RSDP located and validated\r\n");
    } else {
        serial_print("[UEFI-LOADER] WARNING: No valid ACPI RSDP found in EFI Configuration Tables\n");
    }

    /* 2. Locate Graphics Output Protocol (GOP) */
    EFI_GUID gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    EFI_STATUS status = SystemTable->BootServices->LocateProtocol(&gop_guid, NULL, (VOID**)&gop);

    if (status != EFI_SUCCESS || !gop) {
        serial_print("[UEFI-LOADER] ERROR: Failed to locate GOP protocol!\n");
        print_u16(SystemTable, u"[UEFI] ERROR: GOP not found!\r\n");
        return status;
    }

    UINT32 current_mode = gop->Mode->Mode;
    UINT32 max_mode = gop->Mode->MaxMode;
    UINT32 width = gop->Mode->Info->HorizontalResolution;
    UINT32 height = gop->Mode->Info->VerticalResolution;
    UINT32 pitch = gop->Mode->Info->PixelsPerScanLine * 4;
    EFI_PHYSICAL_ADDRESS fb_base = gop->Mode->FrameBufferBase;
    UINTN fb_size = gop->Mode->FrameBufferSize;

    serial_print("[UEFI-LOADER] GOP Mode: ");
    serial_print_dec(current_mode);
    serial_print("/");
    serial_print_dec(max_mode);
    serial_print(", Resolution: ");
    serial_print_dec(width);
    serial_print("x");
    serial_print_dec(height);
    serial_print(", Pitch: ");
    serial_print_dec(pitch);
    serial_print(" bytes\n");

    /* Report exact resolution without discrepancy */
    print_u16(SystemTable, u"[UEFI] GOP active: ");
    print_u16_dec(SystemTable, width);
    print_u16(SystemTable, u"x");
    print_u16_dec(SystemTable, height);
    print_u16(SystemTable, u"x32 linear framebuffer\r\n");

    /* Initialize Boot Info Structure */
    g_boot_info.magic = ELSEA_BOOT_INFO_MAGIC;
    g_boot_info.version = ELSEA_BOOT_INFO_VERSION;
    g_boot_info.struct_size = sizeof(elsea_uefi_boot_info_t);
    g_boot_info.bootloader_version = 0x00040002; /* v4.2 */
    g_boot_info.flags = ELSEA_BOOT_FLAG_GOP_ACTIVE | ELSEA_BOOT_FLAG_LONG_MODE;

    g_boot_info.fb_base = fb_base;
    g_boot_info.fb_size = fb_size;
    g_boot_info.fb_width = width;
    g_boot_info.fb_height = height;
    g_boot_info.fb_pitch = pitch;
    g_boot_info.fb_format = gop->Mode->Info->PixelFormat;
    g_boot_info.uefi_system_table = (uint64_t)SystemTable;
    g_boot_info.com1_baud_rate = 115200;

    /* Draw brief loading screen */
    gop_draw_rect(&g_boot_info, 0, 0, width, height, 0x000F172A);
    gop_draw_rect(&g_boot_info, 0, 0, width, 32, 0x001E293B);
    gop_draw_rect(&g_boot_info, 0, 32, width, 2, 0x000284C7);

    /* 3. Load Kernel Image (kernel64.bin) */
    serial_print("[UEFI-LOADER] Loading 64-bit kernel image (kernel64.bin)...\n");
    print_u16(SystemTable, u"[UEFI] Deploying native 64-bit kernel payload...\r\n");

    EFI_PHYSICAL_ADDRESS kernel_load_addr = 0x01000000; /* 16 MiB load address */
    UINT64 kernel_file_size = 0;
    bool kernel_loaded = false;

    /* Allocate physical pages at 16 MiB (0x01000000) */
    UINTN alloc_pages = 256; /* 1 MiB headroom */
    EFI_STATUS alloc_status = SystemTable->BootServices->AllocatePages(AllocateAddress, EfiLoaderCode, alloc_pages, &kernel_load_addr);
    serial_print("[UEFI-LOADER] AllocatePages at 0x01000000 status: 0x");
    serial_print_hex(alloc_status);
    serial_print("\n");

    /* Deploy embedded kernel image */
    uint64_t embedded_size = (uint64_t)(g_embedded_kernel64_end - g_embedded_kernel64_start);
    if (embedded_size > 0 && embedded_size <= alloc_pages * 4096) {
        uint8_t *dst = (uint8_t*)0x01000000;
        for (uint64_t i = 0; i < embedded_size; i++) {
            dst[i] = g_embedded_kernel64_start[i];
        }
        kernel_file_size = embedded_size;
        kernel_loaded = true;
        serial_print("[UEFI-LOADER] Deployed embedded kernel64.bin (");
        serial_print_dec(kernel_file_size);
        serial_print(" bytes) to physical address 0x01000000\n");
    }

    /* Optional ESP filesystem override */
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    status = SystemTable->BootServices->LocateProtocol(&fs_guid, NULL, (VOID**)&fs);
    if (status == EFI_SUCCESS && fs) {
        EFI_FILE_PROTOCOL *root_dir = NULL;
        status = fs->OpenVolume(fs, &root_dir);
        if (status == EFI_SUCCESS && root_dir) {
            EFI_FILE_PROTOCOL *kernel_file = NULL;
            status = root_dir->Open(root_dir, &kernel_file, u"EFI\\ELSEA\\KERNEL64.BIN", EFI_FILE_MODE_READ, 0);
            if (status != EFI_SUCCESS) {
                status = root_dir->Open(root_dir, &kernel_file, u"EFI\\BOOT\\KERNEL64.BIN", EFI_FILE_MODE_READ, 0);
            }
            if (status == EFI_SUCCESS && kernel_file) {
                UINTN read_size = alloc_pages * 4096;
                status = kernel_file->Read(kernel_file, &read_size, (VOID*)0x01000000);
                if (status == EFI_SUCCESS && read_size > 0) {
                    kernel_file_size = read_size;
                    kernel_loaded = true;
                    serial_print("[UEFI-LOADER] Updated kernel from ESP: ");
                    serial_print_dec(kernel_file_size);
                    serial_print(" bytes\n");
                }
                kernel_file->Close(kernel_file);
            }
            root_dir->Close(root_dir);
        }
    }

    if (!kernel_loaded) {
        serial_print("[UEFI-LOADER] ERROR: No kernel payload available!\n");
        while (1) __asm__ volatile ("hlt");
    }

    g_boot_info.kernel_phys_base   = kernel_load_addr;
    g_boot_info.kernel_virt_base   = kernel_load_addr;
    g_boot_info.kernel_size_bytes  = kernel_file_size;
    g_boot_info.kernel_entry_point = kernel_load_addr;
    g_boot_info.flags             |= ELSEA_BOOT_FLAG_KERNEL_LOADED;

    /* 3b. Load Initrd Image (initrd.tar) */
    serial_print("[UEFI-LOADER] Deploying initial RAM disk (initrd.tar)...\n");
    print_u16(SystemTable, u"[UEFI] Deploying initial RAM disk (initrd.tar)...\r\n");

    EFI_PHYSICAL_ADDRESS initrd_load_addr = 0x04000000; /* 64 MiB boundary */
    UINTN initrd_pages = 512; /* 2 MiB headroom */
    EFI_STATUS initrd_alloc_status = SystemTable->BootServices->AllocatePages(AllocateAddress, EfiLoaderData, initrd_pages, &initrd_load_addr);
    if (initrd_alloc_status != EFI_SUCCESS) {
        initrd_alloc_status = SystemTable->BootServices->AllocatePages(AllocateAnyPages, EfiLoaderData, initrd_pages, &initrd_load_addr);
    }

    UINT64 initrd_size = 0;
    bool initrd_loaded = false;

    uint64_t embedded_initrd_sz = (uint64_t)(g_embedded_initrd64_end - g_embedded_initrd64_start);
    if (embedded_initrd_sz > 0 && embedded_initrd_sz <= initrd_pages * 4096) {
        uint8_t *dst = (uint8_t*)initrd_load_addr;
        for (uint64_t i = 0; i < embedded_initrd_sz; i++) {
            dst[i] = g_embedded_initrd64_start[i];
        }
        initrd_size = embedded_initrd_sz;
        initrd_loaded = true;
        serial_print("[UEFI-LOADER] Deployed embedded initrd64.tar (");
        serial_print_dec(initrd_size);
        serial_print(" bytes) to physical address 0x");
        serial_print_hex(initrd_load_addr);
        serial_print("\n");
    }

    if (fs) {
        EFI_FILE_PROTOCOL *root_dir = NULL;
        status = fs->OpenVolume(fs, &root_dir);
        if (status == EFI_SUCCESS && root_dir) {
            EFI_FILE_PROTOCOL *initrd_file = NULL;
            status = root_dir->Open(root_dir, &initrd_file, u"EFI\\ELSEA\\INITRD.TAR", EFI_FILE_MODE_READ, 0);
            if (status != EFI_SUCCESS) {
                status = root_dir->Open(root_dir, &initrd_file, u"EFI\\BOOT\\INITRD.TAR", EFI_FILE_MODE_READ, 0);
            }
            if (status != EFI_SUCCESS) {
                status = root_dir->Open(root_dir, &initrd_file, u"INITRD.TAR", EFI_FILE_MODE_READ, 0);
            }
            if (status == EFI_SUCCESS && initrd_file) {
                UINTN read_size = initrd_pages * 4096;
                status = initrd_file->Read(initrd_file, &read_size, (VOID*)initrd_load_addr);
                if (status == EFI_SUCCESS && read_size > 0) {
                    initrd_size = read_size;
                    initrd_loaded = true;
                    serial_print("[UEFI-LOADER] Updated initrd from ESP: ");
                    serial_print_dec(initrd_size);
                    serial_print(" bytes\n");
                }
                initrd_file->Close(initrd_file);
            }
            root_dir->Close(root_dir);
        }
    }

    if (initrd_loaded) {
        uint32_t chk = 0;
        uint8_t *p = (uint8_t*)initrd_load_addr;
        for (uint64_t i = 0; i < initrd_size; i++) {
            chk = ((chk << 5) + chk) + p[i];
        }

        g_boot_info.initrd_phys_base  = initrd_load_addr;
        g_boot_info.initrd_size_bytes = initrd_size;
        g_boot_info.initrd_format     = ELSEA_INITRD_FORMAT_TAR;
        g_boot_info.initrd_checksum   = chk;
        g_boot_info.flags            |= ELSEA_BOOT_FLAG_INITRD_LOADED;
        serial_print("[UEFI-LOADER] Initrd registered in boot_info (Checksum: 0x");
        serial_print_hex(chk);
        serial_print(")\n");
    }

    /* 4. Query UEFI Memory Map */
    serial_print("[UEFI-LOADER] Querying memory map...\n");
    UINTN memory_map_size = 0;
    EFI_MEMORY_DESCRIPTOR *memory_map = NULL;
    UINTN map_key = 0;
    UINTN desc_size = 0;
    UINT32 desc_version = 0;

    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, NULL, &map_key, &desc_size, &desc_version);

    /* Allocate buffer with margin */
    memory_map_size += 16 * (desc_size ? desc_size : sizeof(EFI_MEMORY_DESCRIPTOR));
    status = SystemTable->BootServices->AllocatePool(EfiLoaderData, memory_map_size, (VOID**)&memory_map);

    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
    if (status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] ERROR: Failed to get memory map!\n");
        return status;
    }

    UINT64 total_conv = 0;
    UINT64 total_sys = 0;
    UINTN desc_count = memory_map_size / desc_size;

    for (UINTN i = 0; i < desc_count; i++) {
        EFI_MEMORY_DESCRIPTOR *desc = (EFI_MEMORY_DESCRIPTOR*)((uint8_t*)memory_map + (i * desc_size));
        UINT64 bytes = desc->NumberOfPages * 4096;
        total_sys += bytes;
        if (desc->Type == EfiConventionalMemory) {
            total_conv += bytes;
        }
    }

    g_boot_info.mmap_addr              = (uint64_t)memory_map;
    g_boot_info.mmap_size              = memory_map_size;
    g_boot_info.mmap_desc_size         = (uint32_t)desc_size;
    g_boot_info.mmap_desc_version      = desc_version;
    g_boot_info.total_conventional_ram = total_conv;
    g_boot_info.total_system_ram       = total_sys;
    g_boot_info.flags                 |= ELSEA_BOOT_FLAG_MMAP_VALID;

    serial_print("[UEFI-LOADER] Enumerated ");
    serial_print_dec(desc_count);
    serial_print(" descriptors. Usable RAM: ");
    serial_print_dec(total_conv / (1024 * 1024));
    serial_print(" MiB / Total: ");
    serial_print_dec(total_sys / (1024 * 1024));
    serial_print(" MiB\n");

    /* 5. ExitBootServices */
    serial_print("[UEFI-LOADER] Calling ExitBootServices...\n");
    print_u16(SystemTable, u"[UEFI] Exiting UEFI Boot Services & Jumping to Kernel...\r\n");

    status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
    status = SystemTable->BootServices->ExitBootServices(ImageHandle, map_key);

    if (status != EFI_SUCCESS) {
        status = SystemTable->BootServices->GetMemoryMap(&memory_map_size, memory_map, &map_key, &desc_size, &desc_version);
        status = SystemTable->BootServices->ExitBootServices(ImageHandle, map_key);
    }

    if (status != EFI_SUCCESS) {
        serial_print("[UEFI-LOADER] FATAL: ExitBootServices failed!\n");
        while (1) __asm__ volatile ("hlt");
    }

    g_boot_info.flags |= ELSEA_BOOT_FLAG_EBS_SUCCESS;

    serial_print("[UEFI-LOADER] ExitBootServices SUCCESS. Transferring control to 64-bit kernel at 0x01000000...\n");

    /* 6. Jump to 64-bit Native Kernel Entry Point */
    kernel64_entry_t kernel_entry = (kernel64_entry_t)kernel_load_addr;
    kernel_entry(&g_boot_info);

    return EFI_SUCCESS;
}
