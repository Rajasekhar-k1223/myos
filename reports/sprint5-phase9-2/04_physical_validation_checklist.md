# ELSEA OS – Sprint 5 Phase 9.2: Report 04
# Bare-Metal Physical Validation Operator Checklist

**Audit Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Arrow Lake-H / Core Ultra Series 2)  
**Safety Mandate:** 100% NON-DESTRUCTIVE EXECUTION – ZERO INTERNAL DISK MODIFICATIONS  

---

## 1. Pre-Execution Prerequisites Checklist

Before proceeding with physical testing, the operator must verify each item:

- [ ] **Physical Hardware Identified:** Intel Core Ultra 7 255H computer (16 Cores, UEFI Class 3).
- [ ] **AC Power Connected:** Ensure laptop is plugged into mains power to prevent sudden power loss during testing.
- [ ] **External USB Flash Drive Available:** Dedicated disposable USB 3.0/3.2 flash drive ($\ge 4\text{ GB}$).
- [ ] **External Input Devices Connected:**
  - [ ] External USB wired or 2.4GHz wireless keyboard plugged into physical USB-A / USB-C port.
  - [ ] External USB optical mouse plugged into physical USB-A / USB-C port.
- [ ] **Image Verified:** Checked SHA-256 hash of `uefi_disk.img`:
  - Expected: `a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531`.
- [ ] **Internal Drive Identified:** Confirmed the internal NVMe drive model and capacity using `Get-Disk` to ensure it will NOT be targeted.

---

## 2. Flashing & Media Preparation Checklist

- [ ] **Safe Disk Inventory Executed (Windows PowerShell):**
  ```powershell
  Get-Disk | Select-Object Number, FriendlyName, OperationalStatus, Size, BusType
  ```
- [ ] **Target Drive Confirmed:** The selected drive has `BusType: USB` and capacity matches the USB stick ($4\text{ GB} - 64\text{ GB}$).
- [ ] **Internal Windows SSD Excluded:** Confirmed that `BusType: NVMe` (internal Windows drive) is NEVER selected.
- [ ] **Flashing Executed via Rufus:**
  - [ ] Device: Disposable USB Flash Drive.
  - [ ] Boot Selection: `uefi_disk.img` ($256\text{ MB}$).
  - [ ] Target System: `UEFI (non CSM)`.
  - [ ] Partition Scheme: `GPT`.
  - [ ] Write Mode: DD Image Mode (or standard image write).
  - [ ] Flashing completed without error.

---

## 3. UEFI BIOS Configuration Checklist

- [ ] **Reboot to BIOS:** Reboot computer and press **F2** (or **Fn+F2** / **Del** / **F12**).
- [ ] **Secure Boot Status Checked:** Set **Secure Boot** to `Disabled` (required for unsigned development binaries).
- [ ] **Fast Boot Checked:** Set **Fast Boot** to `Disabled` (ensures full USB xHCI controller POST enumeration).
- [ ] **Boot Priority Preserved:** Confirmed that **Windows Boot Manager** remains the default boot priority.
- [ ] **Saved and Exited:** Settings saved cleanly.

---

## 4. Boot Execution & Telemetry Observation Checklist

- [ ] **One-Time Boot Menu:** Power on while pressing **F12** (or **Fn+F12** / **F9**).
- [ ] **Device Selected:** Selected `UEFI: USB Flash Drive, Partition 1`.
- [ ] **Milestone 1 (Bootloader):** Display clears; `[UEFI-LOADER]` diagnostic banner appears on screen.
- [ ] **Milestone 2 (Watchdog):** Displays `Watchdog timer successfully cancelled`.
- [ ] **Milestone 3 (GOP Framebuffer):** High-resolution graphical linear framebuffer initialized.
- [ ] **Milestone 4 (Kernel Handoff):** `ExitBootServices SUCCESS`; control jumps to `0x01000000`.
- [ ] **Milestone 5 (CPU & Paging):** Long mode active; PMM64 frame allocator online; 4-level paging verified.
- [ ] **Milestone 6 (ACPI & APIC):** ACPI tables parsed; Local APIC timer calibrates and enables 100 Hz scheduler.
- [ ] **Milestone 7 (USB xHCI):** xHCI host controller reset; root ports enumerated; USB keyboard & mouse detected.
- [ ] **Milestone 8 (Storage Discovery):** Internal NVMe SSD identified by model name (Read-Only query only).
- [ ] **Milestone 9 (Persistent Root):** Discovers GPT partition 1 on USB drive; validates EXT2 superblock; switches VFS root.
- [ ] **Milestone 10 (Desktop Compositor):** Spawns PID 1; LVGL v8 desktop launches with top panel, dock, and terminal.

---

## 5. Live Interactive Validation Checklist

- [ ] **Mouse Tracking:** Moving physical USB mouse moves the desktop cursor smoothly across the display.
- [ ] **Screen Clamping:** Moving mouse past screen borders clamps cursor to visible display resolution ($1280 \times 800$ or native panel).
- [ ] **Window Focus & Drag:** Left-clicking window titlebar raises window to top z-order; dragging moves window smoothly.
- [ ] **Keyboard Input in Terminal:**
  - [ ] Clicking Terminal brings it into focus.
  - [ ] Typing alphanumeric keys (`a-z`, `0-9`) produces characters in Terminal.
  - [ ] Shift and Caps Lock toggle capitalization properly.
  - [ ] Typing `help` and pressing Enter outputs available shell commands.
  - [ ] Typing `storage_info` displays block device status without disk writes.

---

## 6. Post-Execution Safety Verification Checklist

- [ ] **No Internal Writes:** Confirmed 0 write operations dispatched to the internal Windows SSD.
- [ ] **Reboot to Windows:** Typed `reboot` in Terminal (or power-cycled machine) without USB drive inserted.
- [ ] **Windows 11 Boots Normally:** Microsoft Windows 11 launches cleanly without BitLocker recovery prompts, CHKDSK scans, or partition errors.
- [ ] **Secure Boot Restored:** Re-entered BIOS Setup and restored **Secure Boot** to `Enabled` if desired.
- [ ] **Evidence Collected:** Photographs, screenshots, or serial logs archived in `reports/sprint5-phase9-2/evidence/`.
