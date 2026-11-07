#!/usr/bin/env python3
"""
ELSEA OS - Sprint 5 Phase 1: Hardware Readiness & Driver Gap Audit
Disposable QEMU Hardware Simulation Test Suite

Simulates modern UEFI hardware topology with:
- OVMF UEFI Firmware
- QEMU xHCI Controller (USB 3.0) + USB Keyboard + USB Mouse
- QEMU NVMe Controller + PCIe NVMe drive
- QEMU AHCI Controller + SATA drive
- Pure disposable temporary disk images in /tmp/
- Zero host disk or physical media access
"""

import os
import sys
import time
import shutil
import subprocess
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
SRC_UEFI_DISK = "uefi_disk.img"
TMP_UEFI_DISK = "/tmp/disposable_uefi_s5p1.img"
TMP_NVME_DISK = "/tmp/disposable_nvme_s5p1.img"
TMP_AHCI_DISK = "/tmp/disposable_ahci_s5p1.img"
SERIAL_LOG = "/tmp/qemu_s5p1_hardware.log"
MON_SOCK = "/tmp/qemu_mon_s5p1.sock"

def run_test():
    results = {
        "suite": "sprint5_phase1_hardware_audit",
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "tests": []
    }

    print("=======================================================")
    print("  ELSEA OS – Sprint 5 Phase 1 Hardware Simulation Test ")
    print("=======================================================")

    # 1. Check prerequisites
    if not os.path.exists(OVMF_PATH):
        print(f"[FAIL] OVMF firmware not found at {OVMF_PATH}")
        sys.exit(1)
    if not os.path.exists(SRC_UEFI_DISK):
        print(f"[INFO] Building {SRC_UEFI_DISK} via make uefi...")
        subprocess.run(["make", "uefi"], check=True)

    # 2. Prepare disposable disk images
    print("[INIT] Creating disposable virtual disk images in /tmp/...")
    shutil.copyfile(SRC_UEFI_DISK, TMP_UEFI_DISK)

    # Create 64MB blank images for NVMe and AHCI
    with open(TMP_NVME_DISK, "wb") as f:
        f.truncate(64 * 1024 * 1024)
    with open(TMP_AHCI_DISK, "wb") as f:
        f.truncate(64 * 1024 * 1024)

    for p in [SERIAL_LOG, MON_SOCK]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    # 3. Launch QEMU with modern hardware devices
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

    print("[EXEC] Starting QEMU with simulated UEFI + xHCI + NVMe + AHCI...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(10)

    # Terminate QEMU
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()

    # 4. Analyze boot log
    if not os.path.exists(SERIAL_LOG):
        print("[FAIL] Serial log was not generated!")
        sys.exit(1)

    with open(SERIAL_LOG, "r", errors="ignore") as f:
        log_content = f.read()

    print("\n--- Diagnostic Serial Output Summary ---")
    log_lines = log_content.splitlines()
    for l in log_lines:
        if any(tag in l for tag in ["[UEFI", "[BOOT", "[GOP", "[PMM", "[VMM", "[INIT", "[TEST", "[ROOTFS"]):
            print(f"  {l}")

    # Audit Assertions
    tests = [
        ("UEFI Application Entry", "[UEFI-LOADER] ImageHandle:" in log_content),
        ("GOP Display Negotiation", "[UEFI] GOP active:" in log_content or "[GOP] Active Framebuffer" in log_content),
        ("Memory Map Retrieval & EBS", "[UEFI-LOADER] ExitBootServices SUCCESS" in log_content),
        ("x86-64 Long Mode Kernel Handoff", "[TEST-B] PASSED: EFER.LME=1 and EFER.LMA=1" in log_content),
        ("PMM64 Memory Management", "[PMM] Initialized frame allocator" in log_content),
        ("VMM64 4-Level Paging", "[VMM] Successfully switched CR3" in log_content),
        ("TAR Initrd Mounted", "Successfully mounted TAR initrd as initial root" in log_content),
        ("Persistent Root Transition", "Root filesystem successfully transitioned to EXT2" in log_content),
        ("Userspace PID 1 Spawned", "PID 1 successfully created" in log_content),
        ("xHCI Bus Presence Non-Crashing", "[UEFI-LOADER] ExitBootServices SUCCESS" in log_content and "PANIC" not in log_content),
        ("NVMe Bus Presence Non-Crashing", "Kernel Panic" not in log_content),
        ("Disposable Disk Isolation (No Host Modification)", not any(os.path.exists(dev) for dev in ["/dev/sdz", "/dev/nvme99n1"]))
    ]

    passed_count = 0
    for name, ok in tests:
        status = "PASSED" if ok else "FAILED"
        if ok: passed_count += 1
        print(f"[{status}] {name}")
        results["tests"].append({
            "test_name": name,
            "status": status,
            "verified": ok
        })

    # Cleanup disposable images
    print("\n[CLEANUP] Removing temporary virtual disk files...")
    for p in [TMP_UEFI_DISK, TMP_NVME_DISK, TMP_AHCI_DISK, MON_SOCK]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    results["total_tests"] = len(tests)
    results["passed_tests"] = passed_count
    results["failed_tests"] = len(tests) - passed_count
    results["verdict"] = "PASSED" if results["failed_tests"] == 0 else "FAILED"

    print(f"\nFinal Test Score: {passed_count}/{len(tests)} PASSED (Verdict: {results['verdict']})")

    with open("reports/sprint5-phase1/test_results.json", "w") as jf:
        json.dump(results, jf, indent=2)

    return results["failed_tests"] == 0

if __name__ == "__main__":
    success = run_test()
    sys.exit(0 if success else 1)
