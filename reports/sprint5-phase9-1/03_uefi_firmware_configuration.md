# ELSEA OS – Sprint 5 Phase 9.1: Report 03
# Physical UEFI Firmware Configuration & Security Policy

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H (Arrow Lake-H / Meteor Lake Architecture)  
**Firmware Standard:** UEFI Specification Version 2.8+ / Class 3  

---

## 1. Objective

Document the physical UEFI firmware setup, boot options, and security settings on the target computer. Establish explicit operator guidelines for configuring UEFI options without endangering the host Windows operating system or corrupting NVRAM boot entries.

---

## 2. Target Platform Firmware Inventory

The physical computer hosting this development environment provides modern Intel Arrow Lake / Meteor Lake UEFI Class 3 firmware:

| Firmware Setting | Physical Profile | Operational Requirement for ELSEA OS |
| :--- | :--- | :--- |
| **Firmware Class** | UEFI Class 3 | **Mandatory:** Pure 64-bit UEFI long-mode execution. No legacy BIOS or CSM support. |
| **Secure Boot** | Supported (Enabled by default on Windows 11) | **Action Required:** Unsigned development binaries (`BOOTX64.EFI`) will be rejected by standard Microsoft UEFI CA keys if Secure Boot is `Enabled`. Operator must set Secure Boot to `Disabled` or enroll custom MOK. |
| **Fast Boot** | Enabled by default in OEM setup | **Recommendation:** Disable *Fast Boot* in BIOS Setup to ensure firmware initializes all external USB 3.0/3.2 ports and PCIe controllers prior to OS boot. |
| **Boot Mode** | UEFI Native (GPT) | Matches `uefi_disk.img` GPT layout with FAT32 ESP. |
| **Graphics Output Protocol** | Supported via Intel Arc Graphics | Exposes standard 32-bit linear framebuffer to `BOOTX64.EFI`. |
| **Windows Boot Manager** | Registered in NVRAM (`Boot0001` or `Boot0002`) | **PROTECTED:** Must remain completely untouched. Do NOT edit, delete, or re-order permanent boot entries. |

---

## 3. Secure Boot Policy & Operator Approval Protocol

Because ELSEA OS is an independent native operating system in active development, its bootloader binary (`BOOTX64.EFI`) is not signed with Microsoft's third-party UEFI Certificate Authority key.

### 3.1 Operator Approval Directive
- **Never attempt automated modification of Secure Boot:** Neither the development container nor any software script can or should attempt to alter UEFI NVRAM security variables (`PK`, `KEK`, `db`, `SecureBoot`).
- **Explicit Operator Consent:** The human operator must manually access the UEFI BIOS Setup screen, review the requirement, and approve setting Secure Boot to **Disabled** for the duration of the bare-metal test session.
- **Restoration Protocol:** Following physical validation, the operator can re-enable Secure Boot with a single toggle in BIOS Setup, restoring standard Windows 11 security policies.

---

## 4. Boot Execution via One-Time Boot Menu

To prevent accidental modification of the default operating system boot priority:

> [!IMPORTANT]
> **USE ONE-TIME BOOT MENU ONLY:**
> Do NOT change the permanent Boot Option Priorities list in BIOS setup. Always use the UEFI **One-Time Boot Menu**:
> 1. Power on the machine and immediately press the one-time boot key:
>    - Dell: **F12**
>    - Lenovo: **F12** or **Fn+F12**
>    - HP: **F9** or **Esc** then **F9**
>    - ASUS: **F8** or **Esc**
>    - Acer / MSI / Other: **F12** or **F11**
> 2. The screen displays the one-time boot options:
>    - `Windows Boot Manager (Internal SSD)`
>    - `UEFI: USB Flash Drive, Partition 1` (The disposable USB media)
> 3. Highlight the disposable USB drive and press **Enter**.
> 4. Windows Boot Manager remains intact as the default option on subsequent normal reboots.
