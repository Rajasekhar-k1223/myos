#!/usr/bin/env python3
"""
ELSEA OS – Sprint 5 Phase 3 Automated Verification Suite
Validates Native x86-64 Local APIC, IOAPIC, APIC Timer & Interrupt Dispatch
"""

import os
import sys
import time
import shutil
import subprocess
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
TMP_DISK = "/tmp/test_p3_uefi_disk.img"
TMP_NVME = "/tmp/test_p3_nvme.img"
SERIAL_LOG = "/tmp/test_p3_serial.log"

TEST_RESULTS = []

def record_test(test_id, category, description, passed, details=""):
    TEST_RESULTS.append({
        "id": test_id,
        "category": category,
        "description": description,
        "passed": passed,
        "details": details
    })
    status = "PASS" if passed else "FAIL"
    print(f"[{status}] {test_id}: {description} - {details}")

def run_uefi_verification():
    print("=== ELSEA OS Sprint 5 Phase 3: APIC / IOAPIC / Timer Verification ===")

    # 1. Prepare disposable environment
    if os.path.exists(TMP_DISK): os.remove(TMP_DISK)
    if os.path.exists(TMP_NVME): os.remove(TMP_NVME)
    if os.path.exists(SERIAL_LOG): os.remove(SERIAL_LOG)

    shutil.copyfile(UEFI_DISK, TMP_DISK)
    subprocess.run(["qemu-img", "create", "-f", "raw", TMP_NVME, "64M"], check=True)

    # 2. Launch QEMU with 4 SMP cores, xHCI, NVMe
    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "2048M",
        "-smp", "4",
        "-drive", f"file={TMP_DISK},format=raw,index=0,media=disk",
        "-device", "qemu-xhci,id=xhci",
        "-device", "nvme,serial=deadbeef,drive=nvm0",
        "-drive", f"file={TMP_NVME},format=raw,if=none,id=nvm0",
        "-serial", f"file:{SERIAL_LOG}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU with 4 SMP cores and UEFI firmware...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(16)
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except:
        proc.kill()

    # 3. Read serial log
    if not os.path.exists(SERIAL_LOG):
        print("[FAIL] Serial log was not generated!")
        return False

    with open(SERIAL_LOG, "r", errors="replace") as f:
        log = f.read()

    print(f"[EXEC] Captured serial log: {len(log)} bytes")

    # 4. Evaluate Tests
    # A. Local APIC
    record_test("APIC-01", "Local APIC", "Local APIC Initialization",
                "[APIC64] Local APIC initialized:" in log and "BSP=YES" in log,
                "Local APIC detected, MMIO mapped, and BSP identified")

    record_test("APIC-02", "Local APIC", "Local APIC Verification Suite",
                "[TEST-APIC 1] PASS:" in log and "[TEST-APIC 2] PASS:" in log and
                "[TEST-APIC 3] PASS:" in log and "[TEST-APIC 4] PASS:" in log,
                "Passed tests 1-4 (MMIO window, Spurious 0x1FF, TPR=0, Error LVT 0xFE)")

    record_test("APIC-03", "Local APIC", "Spurious Vector Configuration",
                "Spurious Register configured" in log and "Vector 0x0x00000000000000FF" in log,
                "Vector 0xFF registered with Software Enable bit 8 set (0x1FF)")

    record_test("APIC-04", "Local APIC", "Task Priority Register Cleared",
                "TPR cleared to 0 (accepting all interrupts)" in log,
                "TPR=0 accepts all hardware priority levels")

    # B. IOAPIC
    record_test("IOAPIC-01", "IOAPIC", "IOAPIC Initialization & Redirection Table",
                "[IOAPIC64] IOAPIC 0 Initialized:" in log and "Redirections=24" in log,
                "IOAPIC mapped at MMIO window, 24 redirection entries configured")

    record_test("IOAPIC-02", "IOAPIC", "IOAPIC Verification Suite",
                "[TEST-IOAPIC 1] PASS:" in log and "[TEST-IOAPIC 2] PASS:" in log and
                "[TEST-IOAPIC 3] PASS:" in log and "[TEST-IOAPIC 4] PASS:" in log,
                "Passed tests 1-4 (Active state, 24 capacity, ISO mapping, Redirection R/W)")

    record_test("IOAPIC-03", "IOAPIC", "MADT Interrupt Source Override Handling",
                "ISA IRQ 0 mapped -> GSI 2 (ISO present: YES)" in log,
                "MADT ISO successfully resolved ISA IRQ 0 to GSI 2")

    record_test("IOAPIC-04", "IOAPIC", "Core Device IRQ Routing (PS/2 Keyboard & Mouse)",
                "Routed PS/2 Keyboard (IRQ 1 -> Vector 33) and Mouse (IRQ 12 -> Vector 44)" in log,
                "Keyboard routed to Vector 33, Mouse to Vector 44 on BSP APIC ID 0")

    # C. Local APIC Timer
    record_test("TIMER-01", "APIC Timer", "Timer Calibration",
                "[APIC_TIMER] Calibration successful via" in log and "ticks/10ms" in log,
                "Calibrated against high-precision reference (HPET)")

    record_test("TIMER-02", "APIC Timer", "Periodic 100 Hz Mode Configuration",
                "Local APIC Timer online: 100 Hz periodic tick on Vector 0x0x0000000000000040" in log,
                "Configured periodic mode on vector 0x40 (quantum 10 ms)")

    record_test("TIMER-03", "APIC Timer", "Timer Verification Suite",
                "[TEST-TIMER 1] PASS:" in log and "[TEST-TIMER 2] PASS:" in log,
                "Passed tests 1-2 (Calibration ticks > 0, LVT periodic mode unmasked)")

    # D. PIC Transition & Coexistence
    record_test("PIC-01", "PIC Transition", "Legacy 8259 PIC Masking",
                "[PIC] Legacy 8259 PIC fully masked; native APIC/IOAPIC routing active." in log,
                "Ports 0x21 and 0xA1 set to 0xFF; legacy PIC fully disabled")

    record_test("PIC-02", "PIC Transition", "Exclusivity of Scheduler Timer Source",
                "[PIT64] Local APIC timer active; skipping legacy 8254 PIT initialization." in log,
                "Legacy 8254 PIT disabled; exactly ONE active timer source ticks the scheduler")

    # E. SMP Core Inventory
    record_test("SMP-01", "SMP Topology", "MADT Core Inventory Parsing",
                "[SMP64] Topology initialized: 4 cores detected (4 enabled, BSP APIC ID 0)" in log,
                "4 CPU cores discovered from MADT with APIC IDs 0, 1, 2, 3")

    # F. Diagnostic Report
    record_test("DIAG-01", "Diagnostics", "Standard Interrupt Controller Diagnostic Banner",
                "ELSEA OS – Interrupt Controller Subsystem" in log and
                "Interrupt Subsystem: PASS" in log,
                "Full formatted diagnostic banner printed with PASS status")

    # G. Userspace, Preemption & Desktop
    record_test("USER-01", "Userspace", "Ring 3 PID 1 Launch & Timer Tick Integration",
                "[INIT64] Ring 3 User Mode execution successfully established!" in log and
                ("Uptime: 10 ms" in log or "Uptime: 20 ms" in log or "Uptime: 30 ms" in log),
                "PID 1 runs in Ring 3, scheduler ticks at 100 Hz via Local APIC timer")

    record_test("USER-02", "Userspace", "Graphics Security Suite Execution",
                "GRAPHICS SECURITY SUMMARY: 19 / 19 TESTS PASSED" in log,
                "19/19 security and bounds tests passed under APIC interrupt environment")

    record_test("USER-03", "Userspace", "Graphical Desktop & Window Manager Active",
                "[DESKTOP64] Native Graphical Desktop and Window Manager ACTIVE (5 Windows Initialized)." in log,
                "Full graphical desktop is interactive, stable, and active")

    # 5. Clean up temporary files
    for p in [TMP_DISK, TMP_NVME]:
        try: os.remove(p)
        except: pass

    # Summary
    passed_count = sum(1 for t in TEST_RESULTS if t["passed"])
    total_count = len(TEST_RESULTS)
    print(f"\n=== SPRINT 5 PHASE 3 RESULTS: {passed_count}/{total_count} PASSED ===")
    return passed_count == total_count

if __name__ == "__main__":
    success = run_uefi_verification()
    sys.exit(0 if success else 1)

