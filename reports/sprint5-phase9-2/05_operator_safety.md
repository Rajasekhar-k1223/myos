# ELSEA OS – Sprint 5 Phase 9.2: Report 05
# Hardware Safety Audit & Anti-Destruction Operator Runbook

**Audit Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Host Target Platform:** Intel Core Ultra 7 255H Computer (Arrow Lake-H / Core Ultra Series 2)  
**Safety Mandate:** STRICT NON-DESTRUCTIVE ISOLATION – ZERO INTERNAL DISK MODIFICATIONS  

---

## 1. Safety Directive & Core Principles

The host machine hosts a primary Microsoft Windows 11 installation with personal data, encrypted partitions (BitLocker), and critical operating system files.

**Mandatory Safety Boundaries:**
1. **Never write to physical internal storage:** The internal NVMe drive must never be targeted for write, partition, format, or mount operations.
2. **Never assume disk numbers:** In modern Windows and UEFI environments, disk indices (e.g. `Disk 0`, `Disk 1`) can change across reboots, controller enumerations, and USB port changes.
3. **Never execute blind automated formatting commands:** Commands such as `diskpart clean`, `Format-Volume`, or blind `dd of=/dev/sdX` are strictly prohibited.
4. **Never alter permanent boot order in NVRAM:** The Windows Boot Manager entry must remain the primary default option in UEFI NVRAM. Always use the UEFI One-Time Boot Menu (`F12`).
5. **Never automatically modify firmware settings:** Changes to Secure Boot or Fast Boot must be manually performed and approved by the operator in the physical BIOS Setup utility.

---

## 2. Safe Windows Disk Inventory Query

Prior to writing any image, the operator must execute the standard, read-only PowerShell disk inventory command:

```powershell
Get-Disk | Select-Object Number, FriendlyName, OperationalStatus, Size, BusType
```

### Telemetry Interpretation & Positive Identification

| Property | Internal Windows NVMe SSD (DO NOT TOUCH) | Disposable USB Flash Drive (TARGET) |
| :--- | :--- | :--- |
| **BusType** | `NVMe` (or `PCIe`) | `USB` |
| **FriendlyName** | High-speed PCIe SSD (*Micron 2400*, *Samsung PM9A1*, *WD SN740*, *SK hynix*, etc.) | USB Flash Drive brand (*SanDisk Ultra*, *Kingston DataTraveler*, *Samsung BAR*, etc.) |
| **OperationalStatus** | `Online` | `Online` |
| **Typical Capacity** | $512\text{ GB}$ to $2\text{ TB}$ ($> 500,000,000,000\text{ bytes}$) | $4\text{ GB}$ to $64\text{ GB}$ ($\approx 3,800,000,000 - 62,000,000,000\text{ bytes}$) |
| **PartitionStyle** | `GPT` (Contains Windows ESP, C:, Recovery) | `GPT` or `RAW` (After preparation) |
| **Action** | **STRICTLY EXCLUDED** | **AUTHORIZED FOR FLASHING** |

> [!CAUTION]
> If `BusType` is `NVMe`, or if the capacity is greater than $128\text{ GB}$, the drive is almost certainly the internal Windows disk. **ABORT IMMEDIATELY** if there is any ambiguity.

---

## 3. Dedicated Disposable USB Media Preparation

1. **Physical Isolation:** Use an expendable, dedicated USB stick that contains no needed files.
2. **Flashing with Rufus:**
   - Launch Rufus.
   - Verify that the **Device** field shows the USB drive name, capacity, and `[USB]` tag.
   - Verify that the internal NVMe drive does NOT appear in the dropdown (Rufus hides fixed disks by default).
   - In **Boot selection**, select `uefi_disk.img` ($256\text{ MB}$).
   - Set **Partition scheme** to `GPT`.
   - Set **Target system** to `UEFI (non CSM)`.
   - Click **START** and acknowledge the prompt that all data on the *selected USB drive* will be erased.

---

## 4. UEFI One-Time Boot Menu Protocol

To ensure the host's Windows Boot Manager is never replaced or altered:

1. Insert the prepared USB flash drive into a physical USB 3.0/3.2 port.
2. Reboot the computer while tapping the One-Time Boot Menu key:
   - Dell / Lenovo / MSI: **F12**
   - HP: **F9**
   - ASUS: **F8** or **Esc**
3. Select `UEFI: USB Flash Drive, Partition 1` from the list.
4. **Result:** The system boots ELSEA OS for this single session only. On subsequent normal reboots, the computer will automatically boot back into Windows 11 without operator intervention.

---

## 5. Software Safety Gates in Kernel Code

ELSEA OS enforces multiple software gates to ensure zero physical writes occur:

```c
// Gate 1: src/shared/block/block_device.c
int block_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buffer) {
    if (!dev) return BLOCK_ERR_INVALID;
    if (dev->read_only) {
        return BLOCK_ERR_READONLY; // -5: Immediately rejects write
    }
    return dev->ops->write(dev, lba, count, buffer);
}

// Gate 2: src/arch/x86_64/drivers/nvme/nvme64.c
int nvme64_write(block_device_t* dev, uint64_t lba, uint32_t count, const void* buffer) {
    (void)dev; (void)lba; (void)count; (void)buffer;
    return BLOCK_ERR_READONLY; // Unconditionally returns -5; zero NVMe write commands submitted
}
```

These gates ensure that even if a userspace process attempts to issue block-level write calls, the requests are rejected before reaching hardware submission queues.
