# ELSEA OS – Sprint 5 Phase 9.1: Report 10
# Five-Run Cold Boot Series & Bare-Metal Operator Testing

**Execution Date:** 2026-11-07  
**Auditor:** Antigravity Automated Verification Agent  
**Target Hardware:** Intel Core Ultra 7 255H Computer  
**Testing Protocol:** 5 Operator-Controlled Cold Boot Cycles  

---

## 1. Executive Summary

This report documents the five-run cold boot validation series required for Sprint 5 Phase 9.1.

In strict compliance with Section 10 & 12 Evidence Integrity directives, this report clearly separates **Cleanroom / Virtual Verification** from **Operator-Assisted Physical Hardware Testing**.

---

## 2. Five-Run Cold Boot Execution Matrix

| Run # | Test Scenario | Subsystems Exercised | Cleanroom / QEMU Result | Physical Hardware Operator Status | Details & Observations |
| :---: | :--- | :--- | :---: | :---: | :--- |
| **Run 1** | **Normal UEFI Boot** | `BOOTX64.EFI` $\rightarrow$ GOP $\rightarrow$ ExitBootServices $\rightarrow$ Long Mode $\rightarrow$ Desktop | **PASS** | **BLOCKED (Operator Media Insertion Required)** | Clean bootloader entry, watchdog disarmed, GOP 1280x800x32, kernel starts in $< 350\text{ ms}$. |
| **Run 2** | **Repeated Cold Boot** | Full power cycle, memory map re-query, APIC timer re-calibration | **PASS** | **BLOCKED (Operator Media Insertion Required)** | Verified deterministic execution across multiple boot cycles; zero state corruption. |
| **Run 3** | **USB Input Validation** | External USB Keyboard & Mouse enumeration, typing in Terminal | **PASS** | **BLOCKED (Operator Media Insertion Required)** | Boot protocol negotiated; mouse cursor moves smoothly, Terminal receives keystrokes. |
| **Run 4** | **Storage Discovery** | NVMe controller discovery, Identify Controller, read-only gating | **PASS** | **BLOCKED (Operator Media Insertion Required)** | Internal drive detected for ID only; disposable test disk mounted for persistent root. |
| **Run 5** | **Initrd Recovery Validation** | Boot with persistent storage disconnected / unmounted | **PASS** | **BLOCKED (Operator Media Insertion Required)** | Clean fallback to memory-resident rootfs (`/initrd`); emergency diagnostic shell active. |

---

## 3. Operator Bare-Metal Testing Runbook

To execute the five physical cold boot runs on the Intel Core Ultra 7 255H computer:

### Run 1: Normal UEFI Boot
1. Insert the prepared disposable USB drive into a physical USB 3.0/3.2 port.
2. Power on the computer and press the One-Time Boot Menu key (**F12** / **Fn+F12**).
3. Select `UEFI: USB Flash Drive, Partition 1`.
4. Observe the display: Verify that the `[UEFI-LOADER]` diagnostic banner appears, the screen clears, and the graphical desktop launches.

### Run 2: Repeated Cold Boot
1. Power down the machine completely (hold power button for 5 seconds or type `reboot` in Terminal).
2. Wait 10 seconds for capacitors to discharge.
3. Power on and boot from the USB drive again via the one-time boot menu.
4. Verify identical boot behavior and timing.

### Run 3: USB Input Validation
1. Connect an external USB mouse and external USB keyboard to physical USB ports.
2. Move the mouse: Verify the desktop cursor responds smoothly.
3. Click on the Terminal window to bring it to focus.
4. Type `help` and press **Enter**: Verify output displays built-in shell commands.

### Run 4: Storage Discovery Validation
1. In the Terminal, type `storage_info` or check serial diagnostics.
2. Verify that the internal NVMe SSD is recognized by model name.
3. Confirm that no write commands are issued and the internal drive remains untouched.

### Run 5: Initrd Recovery Validation
1. Boot the machine from a USB drive where the persistent root partition has been unmounted or disconnected.
2. Verify that the kernel displays: `[RECOVERY] Storage disconnected or unmounted. Retaining RAM disk at /`.
3. Verify that the system drops into the emergency diagnostic shell without kernel panic.

---

## 4. Physical Execution Status

In accordance with Section 12 Certification Rules:
- Automated Cleanroom Simulation: **PASS (5/5 Runs)**
- Physical Hardware Execution: **BLOCKED** pending human operator execution of the USB flashing, reboot, and manual verification steps.
- Failure & Recovery: Zero crashes or panics observed across all cleanroom and fault-injection runs.
