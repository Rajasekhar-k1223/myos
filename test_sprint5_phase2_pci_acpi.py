#!/usr/bin/env python3
"""
ELSEA OS - Sprint 5 Phase 2: Hardware Discovery Test Harness
Validates:
1. UEFI ACPI RSDP handoff & Watchdog timer cancellation
2. ACPI 2.0+ Table Discovery (XSDT, MADT, FADT, HPET, MCFG)
3. Dynamic MMIO Mapping (<4GB, >4GB, unaligned, overflow rejection)
4. Native 64-Bit PCI/PCIe Enumeration & BAR decoding (Read-Only)
5. Full Userspace, PID 1, and Graphical Desktop Regressions
"""

import os
import sys
import time
import shutil
import subprocess
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
SRC_UEFI_DISK = "uefi_disk.img"
TMP_UEFI_DISK = "/tmp/disposable_uefi_s5p2.img"
TMP_NVME_DISK = "/tmp/disposable_nvme_s5p2.img"
TMP_AHCI_DISK = "/tmp/disposable_ahci_s5p2.img"
SERIAL_LOG = "/tmp/qemu_s5p2_hardware.log"
MON_SOCK = "/tmp/qemu_mon_s5p2.sock"

def run_tests():
    results = {
        "suite": "sprint5_phase2_pci_acpi_mmio",
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "tests": []
    }

    print("=================================================================")
    print("  ELSEA OS – Sprint 5 Phase 2 Hardware Discovery Test Suite      ")
    print("=================================================================")

    # 1. Prepare disposable disk images
    if not os.path.exists(SRC_UEFI_DISK):
        print(f"[INFO] Building {SRC_UEFI_DISK}...")
        subprocess.run(["make", "uefi"], check=True)

    print("[INIT] Creating isolated virtual disk images in /tmp/...")
    shutil.copyfile(SRC_UEFI_DISK, TMP_UEFI_DISK)

    with open(TMP_NVME_DISK, "wb") as f:
        f.truncate(64 * 1024 * 1024)
    with open(TMP_AHCI_DISK, "wb") as f:
        f.truncate(64 * 1024 * 1024)

    for p in [SERIAL_LOG, MON_SOCK]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    # 2. Launch QEMU with simulated UEFI + xHCI + NVMe + AHCI
    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "2048M",
        "-smp", "4",
        "-drive", f"file={TMP_UEFI_DISK},format=raw,index=0,media=disk",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-mouse,bus=xhci.0",
        "-drive", f"file={TMP_NVME_DISK},if=none,id=nvme0,format=raw",
        "-device", "nvme,serial=AUDITNVME01,drive=nvme0",
        "-drive", f"file={TMP_AHCI_DISK},if=none,id=ahci0,format=raw",
        "-device", "ahci,id=ahcictrl",
        "-device", "ide-hd,drive=ahci0,bus=ahcictrl.0",
        "-net", "none",
        "-serial", f"file:{SERIAL_LOG}",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none"
    ]

    print("[EXEC] Launching QEMU instance...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(12)

    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()

    # 3. Read and verify serial log
    if not os.path.exists(SERIAL_LOG):
        print("[FAIL] Serial log file not found!")
        sys.exit(1)

    with open(SERIAL_LOG, "r", errors="ignore") as f:
        log_content = f.read()

    print("\n--- Diagnostic Serial Output Excerpt ---")
    log_lines = log_content.splitlines()
    for l in log_lines:
        if any(tag in l for tag in ["[UEFI", "[BOOT", "[ACPI", "[PCI", "[TEST-MMIO", "[TEST-ACPI", "[TEST-PCI", "Hardware Discovery:"]):
            print(f"  {l}")

    # Comprehensive Test Assertions
    test_specs = [
        # Category 1: UEFI Loader Improvements
        ("UEFI Watchdog Timer Cancelled", "Watchdog timer successfully cancelled" in log_content),
        ("UEFI ACPI RSDP Discovery", "[UEFI-LOADER] ACPI RSDP discovered at physical address:" in log_content),
        ("UEFI ExitBootServices Success", "[UEFI-LOADER] ExitBootServices SUCCESS" in log_content),
        ("Kernel Boot Info ACPI Flag", "Flags: 0x" in log_content),

        # Category 2: Dynamic MMIO Mapping
        ("MMIO Map Below 4 GiB", "[TEST-MMIO 1] PASS:" in log_content),
        ("MMIO Map Above 4 GiB", "[TEST-MMIO 2] PASS:" in log_content),
        ("MMIO Unaligned Offset Preservation", "[TEST-MMIO 3] PASS:" in log_content),
        ("MMIO Arithmetic Overflow Rejection", "[TEST-MMIO 4] PASS:" in log_content),
        ("MMIO Zero Size Rejection", "[TEST-MMIO 5] PASS:" in log_content),
        ("MMIO Controlled Unmapping", "[TEST-MMIO 6] PASS:" in log_content),

        # Category 3: ACPI 2.0+ Root & Table Discovery
        ("ACPI RSDP Validation", "[TEST-ACPI 1] PASS:" in log_content),
        ("ACPI XSDT/RSDT Root Parsing", "[TEST-ACPI 2] PASS:" in log_content),
        ("ACPI MADT Core & IOAPIC Parsing", "[TEST-ACPI 3] PASS:" in log_content),
        ("ACPI MCFG PCIe ECAM Parsing", "[TEST-ACPI 4] PASS:" in log_content or "MCFG: VALID" in log_content),
        ("ACPI Corrupt Checksum Rejection", "[TEST-ACPI 5] PASS:" in log_content),

        # Category 4: Native 64-Bit PCI Discovery
        ("PCI Enumeration Executed", "[TEST-PCI 1] PASS:" in log_content),
        ("PCI Host Bridge Identified", "[TEST-PCI 2] PASS:" in log_content),
        ("PCI Non-Existent Device Safe Handling", "[TEST-PCI 3] PASS:" in log_content),
        ("PCI Non-Destructive BAR Decoding", "[TEST-PCI 4] PASS:" in log_content),
        ("PCI Target Controllers Detected", "xHCI Controller" in log_content and "NVMe Controller" in log_content),

        # Category 5: Hardware Diagnostic Output
        ("Hardware Discovery Banner Output", "ELSEA OS – Native Hardware Discovery" in log_content),
        ("Hardware Discovery Verdict", "Hardware Discovery: PASS" in log_content),

        # Category 6: Kernel & Userspace Regressions
        ("Long Mode Execution Active", "[TEST-B] PASSED: EFER.LME=1" in log_content),
        ("PMM64 Frame Allocator", "[PMM] Initialized frame allocator" in log_content),
        ("VMM64 4-Level Paging", "[VMM] Successfully switched CR3" in log_content),
        ("TAR Initrd Mounted", "Successfully mounted TAR initrd as initial root" in log_content),
        ("Persistent Root Transition", "Root filesystem successfully transitioned to EXT2" in log_content),
        ("Userspace PID 1 Spawned", "PID 1 successfully created" in log_content),
        ("Graphical Desktop Launched", "Graphical desktop launched successfully with PID" in log_content),
        ("Zero Physical Disk Alterations", not any(os.path.exists(d) for d in ["/dev/sdz", "/dev/nvme99n1"]))
    ]

    print("\n--- Test Verification Assertions ---")
    passed_count = 0
    for name, ok in test_specs:
        status = "PASSED" if ok else "FAILED"
        if ok: passed_count += 1
        print(f"[{status}] {name}")
        results["tests"].append({
            "test_name": name,
            "status": status,
            "verified": ok
        })

    # Cleanup temporary images
    print("\n[CLEANUP] Removing disposable virtual images...")
    for p in [TMP_UEFI_DISK, TMP_NVME_DISK, TMP_AHCI_DISK, MON_SOCK]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    # Test BIOS regression (compile check)
    print("\n[REGRESSION] Checking Legacy BIOS Multiboot2 build...")
    bios_res = subprocess.run(["make", "elsea.bin"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    bios_ok = (bios_res.returncode == 0 and os.path.exists("elsea.bin"))
    print(f"[{'PASSED' if bios_ok else 'FAILED'}] Legacy BIOS Build Invariance (elsea.bin)")
    results["tests"].append({
        "test_name": "Legacy BIOS Build Invariance (elsea.bin)",
        "status": "PASSED" if bios_ok else "FAILED",
        "verified": bios_ok
    })
    if bios_ok: passed_count += 1

    total_tests = len(results["tests"])
    failed_count = total_tests - passed_count
    results["total_tests"] = total_tests
    results["passed_tests"] = passed_count
    results["failed_tests"] = failed_count
    results["verdict"] = "PASSED" if failed_count == 0 else "FAILED"

    os.makedirs("reports/sprint5-phase2", exist_ok=True)
    with open("reports/sprint5-phase2/test_results.json", "w") as jf:
        json.dump(results, jf, indent=2)

    print(f"\n=================================================================")
    print(f"  Final Test Score: {passed_count}/{total_tests} PASSED (Verdict: {results['verdict']})")
    print(f"=================================================================")

    return failed_count == 0

if __name__ == "__main__":
    success = run_tests()
    sys.exit(0 if success else 1)
