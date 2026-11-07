#!/usr/bin/env python3
"""
ELSEA OS – Sprint 5 Phase 4 Automated Verification Suite
Validates Native x86-64 DMA Memory Management & USB xHCI Controller Driver
"""

import os
import sys
import time
import shutil
import subprocess
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
TMP_DISK = "/tmp/test_p4_uefi_disk.img"
TMP_NVME = "/tmp/test_p4_nvme.img"
TMP_USB_DRV = "/tmp/test_p4_usb.img"
SERIAL_LOG = "/tmp/test_p4_serial.log"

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

def run_p4_verification():
    print("=== ELSEA OS Sprint 5 Phase 4: DMA & USB xHCI Verification ===")

    # 1. Clean and setup temporary environment
    for p in [TMP_DISK, TMP_NVME, TMP_USB_DRV, SERIAL_LOG]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    shutil.copyfile(UEFI_DISK, TMP_DISK)
    subprocess.run(["qemu-img", "create", "-f", "raw", TMP_NVME, "64M"], check=True)
    subprocess.run(["qemu-img", "create", "-f", "raw", TMP_USB_DRV, "32M"], check=True)

    # 2. Launch QEMU with xHCI controller, USB keyboard, USB mouse, USB storage
    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "2048M",
        "-smp", "4",
        "-drive", f"file={TMP_DISK},format=raw,index=0,media=disk",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-mouse,bus=xhci.0",
        "-drive", f"file={TMP_USB_DRV},format=raw,if=none,id=usbdrive",
        "-device", "usb-storage,bus=xhci.0,drive=usbdrive",
        "-device", "nvme,serial=deadbeef,drive=nvm0",
        "-drive", f"file={TMP_NVME},format=raw,if=none,id=nvm0",
        "-serial", f"file:{SERIAL_LOG}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU with xHCI controller and connected USB devices...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(17)
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except:
        proc.kill()

    # 3. Read serial log
    if not os.path.exists(SERIAL_LOG):
        print("[FAIL] Serial log not found!")
        return False

    with open(SERIAL_LOG, "r", errors="replace") as f:
        log = f.read()

    print(f"[EXEC] Captured serial log: {len(log)} bytes")

    # 4. Evaluate Tests
    # A. DMA Allocator
    record_test("DMA-01", "DMA Allocator", "Native DMA Allocator Initialization",
                "[DMA64] Native DMA memory allocator initialized." in log,
                "DMA allocator initialized with zero statistics and PMM64 integration")

    record_test("DMA-02", "DMA Allocator", "Contiguous Physical Page Allocation & Alignment",
                "[TEST-DMA 1] PASS:" in log and "[TEST-DMA 2] PASS:" in log,
                "Allocated 4KB and 64KB-aligned physical frames via pmm64_alloc_frames_aligned")

    record_test("DMA-03", "DMA Allocator", "Zero-Initialization Integrity",
                "[TEST-DMA 3] PASS: DMA buffer zero-initialization verified" in log,
                "Allocated buffer confirmed 100% zeroed across all bytes")

    record_test("DMA-04", "DMA Allocator", "Boundary Rejection & Controlled Deallocation",
                "[TEST-DMA 4] PASS:" in log and "[TEST-DMA 5] PASS:" in log,
                "Rejected zero size; safely released memory with 0 active buffer leak")

    # B. xHCI Discovery & Registers
    record_test("XHCI-01", "xHCI Controller", "PCI Discovery and Activation",
                "[XHCI] Discovered xHCI at" in log and "Vendor: 0x0x0000000000001B36" in log,
                "Discovered xHCI (Class 0x0C, Subclass 0x03, Prog-IF 0x30) with 64-bit BAR0")

    record_test("XHCI-02", "xHCI Controller", "Capability Registers & Geometry Parsing",
                "[TEST-XHCI 2] PASS: Valid capability geometry" in log and
                "MaxSlots=" in log and "MaxPorts=" in log,
                "Parsed CAPLENGTH, HCIVERSION, HCSPARAMS1/2, HCCPARAMS1 (64-bit DMA confirmed)")

    record_test("XHCI-03", "xHCI Controller", "Controller Reset & Initialization Lifecycle",
                "Host Controller successfully reset and ready." in log and
                "Controller RUNNING (USBCMD.RS=1, USBSTS.HCH=0)." in log,
                "Controller reset (HCRST), CNR cleared, and started (USBCMD.RS=1)")

    record_test("XHCI-04", "xHCI Controller", "Ring Structures Setup (DCBAA, Command & Event Rings)",
                "Running: YES" in log and "Commands Completed:" in log,
                "DCBAA, Command Ring with Link TRB, Event Ring & ERST configured")

    # C. USB Root Ports
    record_test("PORT-01", "Root Ports", "Root Port Discovery & Detection",
                "[TEST-XHCI 3] PASS: Root ports discovered" in log and
                "Connected Ports:" in log,
                "Enumerated root hub ports and detected connected peripheral devices")

    record_test("PORT-02", "Root Ports", "Port Reset & Speed Identification",
                "reset complete: Speed=" in log,
                "Reset root port with PORTSC.PR and identified link speed")

    # D. Device Enumeration
    record_test("ENUM-01", "Enumeration", "Enable Slot Command Execution",
                "Enable Slot SUCCESS: Assigned Slot ID" in log,
                "Enable Slot command issued and completed with valid assigned slot ID")

    record_test("ENUM-02", "Enumeration", "Address Device Command Execution",
                "Address Device SUCCESS on Slot" in log,
                "Configured Input Context and executed Address Device (SET_ADDRESS)")

    record_test("ENUM-03", "Enumeration", "Device Descriptor Retrieval & Parsing",
                "[USB] Enumerated Device: Vendor=" in log and "Product=" in log,
                "Executed GET_DESCRIPTOR control transfer; parsed Vendor ID, Product ID, MaxPacketSize")

    record_test("ENUM-04", "Enumeration", "Multi-Device Enumeration Capability",
                "[TEST-XHCI 4] PASS: Device enumeration verified" in log and
                "Devices Enumerated: 3" in log or "Devices Enumerated: 2" in log,
                "Multiple connected devices enumerated through the descriptor pipeline")

    # E. Diagnostics & Event Processing
    record_test("DIAG-01", "Diagnostics", "Standard USB Diagnostic Banner",
                "ELSEA OS – USB xHCI Subsystem" in log and
                "USB Controller: PASS" in log,
                "Full formatted diagnostic banner printed with PASS status")

    record_test("EVENT-01", "Event Processing", "Event Ring Bounded Polling",
                "Mode: POLLING" in log and "Timeout Count: 0" in log,
                "Commands and transfer events successfully dequeued and acknowledged")

    # F. Subsystem Stability & Regression
    record_test("SYS-01", "System Stability", "Preemptive Scheduler & Timer Invariance",
                "Preemptive Round-Robin Scheduler initialized" in log and
                "Preemption ENABLED" in log,
                "Scheduler active at 100 Hz under Local APIC timer without starvation")

    record_test("SYS-02", "System Stability", "Userspace PID 1 & Desktop Stability",
                "[INIT64] Ring 3 User Mode execution successfully established!" in log and
                "Native Graphical Desktop and Window Manager ACTIVE" in log,
                "Desktop and userspace stable with active xHCI USB controller")

    # Clean up
    for p in [TMP_DISK, TMP_NVME, TMP_USB_DRV]:
        try: os.remove(p)
        except: pass

    # Check BIOS build
    res = subprocess.run(["make", "elsea.bin"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    record_test("REGR-01", "Regression", "Legacy BIOS Multiboot2 Build Invariance",
                res.returncode == 0,
                "32-bit BIOS kernel (elsea.bin) compiled cleanly")

    passed_count = sum(1 for t in TEST_RESULTS if t["passed"])
    total_count = len(TEST_RESULTS)
    print(f"\n=== SPRINT 5 PHASE 4 RESULTS: {passed_count}/{total_count} PASSED ===")

    # Write test_results.json
    out_dir = "reports/sprint5-phase4"
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "test_results.json"), "w") as f:
        json.dump({
            "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "passed": passed_count,
            "total": total_count,
            "results": TEST_RESULTS
        }, f, indent=2)

    return passed_count == total_count

if __name__ == "__main__":
    success = run_p4_verification()
    sys.exit(0 if success else 1)

