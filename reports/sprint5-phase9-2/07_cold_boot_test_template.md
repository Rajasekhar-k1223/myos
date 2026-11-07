# ELSEA OS – Sprint 5 Phase 9.2: Report 07
# Operator Cold Boot Test Protocol & Execution Template

**Audit Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Arrow Lake-H)  

---

## 1. Objective & Protocol

This document provides structured test run sheets for executing and recording the five operator-controlled physical tests on the Intel Core Ultra 7 255H hardware.

If physical execution has not yet been conducted by the operator, each test remains marked **`BLOCKED_OPERATOR`**.

---

## 2. Five-Test Physical Validation Matrix

### Test 1: Normal Bare-Metal UEFI Boot
- **Objective:** Verify `BOOTX64.EFI`, watchdog cancellation, GOP linear framebuffer, memory map retrieval, long-mode kernel transition, and desktop startup.
- **Hardware Profile:** Intel Core Ultra 7 255H, 16 Cores, UEFI Class 3.
- **Artifact Hash:** `uefi_disk.img` (`a56bf03219af7429c2c3716fab46858a18f6c42902fbc4bc191e230ae61f3531`).
- **Operator Steps:**
  1. Insert prepared disposable USB drive.
  2. Power on computer and press `F12` for One-Time Boot Menu.
  3. Select `UEFI: USB Flash Drive, Partition 1`.
  4. Observe video output and desktop launch.
- **Expected Result:** `[UEFI-LOADER]` diagnostic banner appears, screen initializes at native GOP resolution, kernel starts, and LVGL desktop appears in $< 350\text{ ms}$.
- **Actual Result (Current):** Awaiting physical execution by operator.
- **Evidence Path:** `reports/sprint5-phase9-2/evidence/bootloader/`
- **Classification:** **`BLOCKED_OPERATOR`**

---

### Test 2: Cold Boot Stability (Five Power Cycles)
- **Objective:** Verify deterministic cold boot execution across 5 consecutive complete power-off/power-on cycles.
- **Operator Steps:**
  1. Boot ELSEA OS cleanly from USB.
  2. In Terminal, type `reboot` (or hold power button 5s to shut down).
  3. Wait 10 seconds for hardware power rail discharge.
  4. Power on and select USB drive via `F12`.
  5. Repeat for Cycles 1, 2, 3, 4, and 5.
- **Execution Log Template:**

| Power Cycle | Timestamp | Bootloader Entry | Kernel Init | Desktop Reached | Cold Boot Outcome |
| :---: | :---: | :---: | :---: | :---: | :---: |
| **Cycle 1** | *[YYYY-MM-DD HH:MM:SS]* | Pending | Pending | Pending | `BLOCKED_OPERATOR` |
| **Cycle 2** | *[YYYY-MM-DD HH:MM:SS]* | Pending | Pending | Pending | `BLOCKED_OPERATOR` |
| **Cycle 3** | *[YYYY-MM-DD HH:MM:SS]* | Pending | Pending | Pending | `BLOCKED_OPERATOR` |
| **Cycle 4** | *[YYYY-MM-DD HH:MM:SS]* | Pending | Pending | Pending | `BLOCKED_OPERATOR` |
| **Cycle 5** | *[YYYY-MM-DD HH:MM:SS]* | Pending | Pending | Pending | `BLOCKED_OPERATOR` |

- **Actual Result (Current):** Awaiting physical execution by operator.
- **Evidence Path:** `reports/sprint5-phase9-2/evidence/cold_boot/`
- **Classification:** **`BLOCKED_OPERATOR`**

---

### Test 3: Physical USB HID Peripheral Interaction
- **Objective:** Verify that an external USB wired keyboard and mouse operate interactively in the native desktop.
- **Connected Peripherals:** External USB Keyboard (USB-A/C Port), External USB Mouse (USB-A/C Port).
- **Operator Steps:**
  1. Move physical mouse: Confirm desktop cursor moves smoothly and clamps to screen bounds.
  2. Click Terminal window: Confirm window gains focus and rises to top z-order.
  3. Drag window title bar: Confirm smooth window dragging without visual artifacts.
  4. Type in Terminal: Type `help`, `ls`, and test Shift/Caps Lock keys.
- **Expected Result:** Cursor tracks mouse; terminal displays typed characters and executes commands.
- **Actual Result (Current):** Awaiting physical execution by operator.
- **Evidence Path:** `reports/sprint5-phase9-2/evidence/usb_input/`
- **Classification:** **`BLOCKED_OPERATOR`**

---

### Test 4: Safe Read-Only Storage Discovery
- **Objective:** Verify PCIe NVMe controller identification without accessing or modifying internal Windows partitions.
- **Operator Steps:**
  1. In the Terminal, type `storage_info`.
  2. Observe output: Verify internal NVMe SSD model name is printed.
  3. Confirm that no write commands are issued and internal partitions are NOT mounted.
- **Expected Result:** Internal SSD identified by model name; partition table inspection bypassed for host SSD; zero writes dispatched.
- **Actual Result (Current):** Awaiting physical execution by operator.
- **Evidence Path:** `reports/sprint5-phase9-2/evidence/storage_discovery/`
- **Classification:** **`BLOCKED_OPERATOR`**

---

### Test 5: Controlled Recovery & Initrd Fallback
- **Objective:** Verify clean recovery fallback to `/initrd` when persistent storage is unavailable.
- **Operator Steps:**
  1. In a controlled test setup (or with persistent partition absent on test USB), boot ELSEA OS.
  2. Observe console messages: Confirm kernel displays `[RECOVERY] Storage disconnected or unmounted. Retaining RAM disk at /`.
  3. Confirm emergency shell provides access to recovery commands (`help`, `ls /initrd`, `meminfo`, `reboot`).
- **Expected Result:** System retains RAM disk rootfs and provides diagnostic shell without kernel panic.
- **Actual Result (Current):** Awaiting physical execution by operator.
- **Evidence Path:** `reports/sprint5-phase9-2/evidence/recovery/`
- **Classification:** **`BLOCKED_OPERATOR`**
