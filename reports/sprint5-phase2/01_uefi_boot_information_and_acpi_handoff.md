# ELSEA OS – Sprint 5 Phase 2: Report 01
# UEFI Boot Information & ACPI RSDP Handoff

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Active Branch:** `feature/elsea-sprint5-phase2-pci-acpi-mmio`  
**Base Commit:** `fca9ffe`  
**Frozen Baseline:** `1c8ab53` (Confirmed Frozen)  
**Target Architecture:** x86-64 Native UEFI (EDK II OVMF / Bare Metal Class 3)  

---

## 1. Executive Summary

This report documents the implementation and verification of the UEFI bootloader improvements in `src/uefi/main.c` and `src/uefi/efi_types.h`. In Sprint 5 Phase 1, the audit identified that ACPI RSDP discovery was missing in the UEFI loader and that the firmware watchdog timer was not cancelled prior to kernel handoff.
In Phase 2, both capabilities have been implemented, verified, and integrated cleanly into the existing bootloader handoff ABI (`elsea_uefi_boot_info_t`) without breaking compatibility.

---

## 2. Source Code Modifications

### 2.1 EFI Types & Prototypes (`src/uefi/efi_types.h`)
The following structures and GUIDs were defined:

```c
#define EFI_ACPI_20_TABLE_GUID \
    { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } }

#define EFI_ACPI_10_TABLE_GUID \
    { 0xeb9d2d30, 0x2d88, 0x11d3, { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } }

typedef EFI_STATUS (EFIAPI *EFI_SET_WATCHDOG_TIMER)(
    UINTN Timeout,
    UINT64 WatchdogCode,
    UINTN DataSize,
    CHAR16 *WatchdogData
);
```
The `SetWatchdogTimer` member in `struct _EFI_BOOT_SERVICES` was updated with the exact function pointer signature matching the UEFI Specification 2.8+.

### 2.2 Watchdog Timer Cancellation (`src/uefi/main.c`)
During bare-metal execution, UEFI firmware arms a default 5-minute hardware watchdog timer to reboot defective operating systems. `main.c` now cancels this timer immediately upon entering `efi_main`:

```c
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
```

### 2.3 ACPI RSDP Discovery & Validation Pipeline (`src/uefi/main.c`)
The bootloader scans `SystemTable->ConfigurationTable`:
1. **Primary Search:** Compares vendor GUIDs against `EFI_ACPI_20_TABLE_GUID`.
2. **Fallback Search:** Compares against `EFI_ACPI_10_TABLE_GUID`.
3. **Validation Helper (`validate_rsdp`):**
   - Verifies 8-byte ASCII signature `"RSD PTR "`.
   - Validates the standard 20-byte checksum ($\sum_{i=0}^{19} b_i \equiv 0 \pmod{256}$).
   - If `revision >= 2`, validates the 36-byte extended checksum ($\sum_{i=0}^{35} b_i \equiv 0 \pmod{256}$).
4. **Boot Information Registration:**
   - Stores physical 64-bit address in `g_boot_info.acpi_rsdp`.
   - Sets capability bit `g_boot_info.flags |= ELSEA_BOOT_FLAG_ACPI_FOUND`.

```c
if (rsdp_addr) {
    g_boot_info.acpi_rsdp = (uint64_t)rsdp_addr;
    g_boot_info.flags |= ELSEA_BOOT_FLAG_ACPI_FOUND;
    serial_print("[UEFI-LOADER] ACPI RSDP discovered at physical address: ");
    serial_print_hex((uint64_t)rsdp_addr);
    serial_print(is_acpi_v2 ? " (ACPI 2.0+ XSDT Validated)\n" : " (ACPI 1.0 RSDT Validated)\n");
    print_u16(SystemTable, u"[UEFI] ACPI RSDP located and validated\r\n");
}
```

---

## 3. Verification & Live Boot Diagnostics

During automated QEMU execution (`test_sprint5_phase2_pci_acpi.py`), the serial port logged:

```text
[UEFI-LOADER] Watchdog timer successfully cancelled (Status: EFI_SUCCESS)
[UEFI-LOADER] ACPI RSDP discovered at physical address: 0x000000007F77E014 (ACPI 2.0+ XSDT Validated)
[UEFI] ACPI RSDP located and validated
...
[BOOT] Boot Info Address: 0x000000007DE47460
[BOOT] Magic: 0x454C5345 ('ELSE') [VALIDATED]
[BOOT] ABI Version: 3 [VALIDATED]
[BOOT] Flags: 0x000000000000006F (ELSEA_BOOT_FLAG_ACPI_FOUND active)
```

### Pointer Ownership & Memory Lifetime:
- **`acpi_rsdp`:** The physical pointer references memory allocated by the firmware in `EfiACPIReclaimMemory`. `pmm64` explicitly preserves this region as used/reserved memory. It remains valid throughout the entire operational lifetime of the operating system.
- **Kernel & Initrd:** Embedded payloads are copied into conventional RAM and marked reserved in `pmm64`.
