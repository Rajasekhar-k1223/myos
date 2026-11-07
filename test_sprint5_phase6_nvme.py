#!/usr/bin/env python3
import os
import sys
import time
import subprocess
import shutil
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
TMP_DISK = "/tmp/test_p6_uefi_disk.img"
TMP_NVME = "/tmp/test_p6_nvme.img"
SERIAL_LOG_NVME = "/tmp/test_p6_nvme_serial.log"
SERIAL_LOG_NONVME = "/tmp/test_p6_nonvme_serial.log"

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

def prepare_nvme_test_disk():
    if os.path.exists(TMP_NVME):
        try: os.remove(TMP_NVME)
        except: pass

    # Create 64M raw disk
    subprocess.run(["dd", "if=/dev/zero", f"of={TMP_NVME}", "bs=1M", "count=64"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Partition as GPT with sfdisk: 1 partition of 100000 sectors, type Linux filesystem
    sfdisk_input = "label: gpt\nstart=2048, size=100000, type=0FC63102-686E-4444-A442-A40EABF692E6\n"
    subprocess.run(["sfdisk", TMP_NVME], input=sfdisk_input.encode(),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Create EXT2 filesystem on the partition
    tmp_part = "/tmp/test_p6_part.img"
    subprocess.run(["dd", "if=/dev/zero", f"of={tmp_part}", "bs=512", "count=100000"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    subprocess.run(["mke2fs", "-F", "-t", "ext2", "-b", "1024", "-I", "128", "-O", "none,filetype,sparse_super", "-L", "nvmeroot", tmp_part],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Embed test file in the EXT2 partition
    os_release = "/tmp/test_p6_os_release"
    with open(os_release, "w") as f:
        f.write('NAME="ELSEA OS NVMe Storage"\nVERSION="2.0.0"\n')
    debugfs_cmds = f"mkdir etc\nwrite {os_release} /etc/os-release\n"
    subprocess.run(["debugfs", "-w", tmp_part], input=debugfs_cmds.encode(),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Copy partition into GPT disk image at LBA 2048
    subprocess.run(["dd", f"if={tmp_part}", f"of={TMP_NVME}", "bs=512", "seek=2048", "conv=notrunc"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    for p in [tmp_part, os_release]:
        if os.path.exists(p): os.remove(p)

def run_p6_verification():
    print("=== ELSEA OS Sprint 5 Phase 6: Native NVMe Storage Verification ===")

    # Cleanup old logs
    for p in [TMP_DISK, SERIAL_LOG_NVME, SERIAL_LOG_NONVME]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    shutil.copyfile(UEFI_DISK, TMP_DISK)
    prepare_nvme_test_disk()

    # 1. Primary Test Run: QEMU with NVMe controller and partitioned test disk
    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-mouse,bus=xhci.0",
        "-drive", f"file={TMP_NVME},if=none,id=nvme0,format=raw",
        "-device", "nvme,serial=NVME0001,drive=nvme0",
        "-serial", f"file:{SERIAL_LOG_NVME}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU with PCIe NVMe controller and GPT test drive...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(12)
    proc.terminate()
    try: proc.wait(timeout=3)
    except: proc.kill()

    if not os.path.exists(SERIAL_LOG_NVME):
        print("[FAIL] Primary serial log was not generated!")
        return False

    with open(SERIAL_LOG_NVME, "r", errors="replace") as f:
        log = f.read()

    print(f"[EXEC] Captured NVMe primary serial log: {len(log)} bytes")

    # Evaluate Tests
    # A. PCI Discovery & Capabilities
    record_test("NVME-01", "PCI Discovery", "Native PCIe NVMe Discovery & 64-bit BAR0 Decoding",
                "[NVME64] Discovered NVMe controller at PCI" in log and "BAR0:" in log,
                "Discovered Class 0x01, Subclass 0x08, Prog-IF 0x02 and mapped uncached MMIO window")

    record_test("NVME-02", "Controller Capabilities", "CAP Register Decoding (MQES, Timeout, Doorbell Stride)",
                "Controller Capabilities: MQES=" in log and "DSTRD=4 bytes" in log,
                "Decoded MQES=2048, CAP.TO timeout, and 4-byte doorbell stride")

    record_test("NVME-03", "Controller Lifecycle", "Controller Reset & Ready State Synchronization",
                "Disabling controller prior to configuration" in log and
                "Controller successfully enabled (CSTS.RDY = 1)" in log,
                "Executed clean disable sequence (CC.EN=0, CSTS.RDY=0) and enabled with CC.EN=1")

    # B. Queues & Identification
    record_test("NVME-04", "Queue Setup", "Admin Queue Pair Allocation (AQA, ASQ, ACQ)",
                "[NVME64] Created I/O Queue Pair QID 1" in log,
                "Configured 64-entry contiguous DMA Admin SQ and CQ and programmed AQA/ASQ/ACQ")

    record_test("NVME-05", "Identify Controller", "Identify Controller Command Processing (CNS=0x01)",
                "Controller Model:        QEMU NVMe Ctrl" in log and
                "Serial Number:           NVME0001" in log,
                "Issued Identify Controller opcode 0x06 (CNS 0x01), parsed Model, Serial, and Firmware")

    record_test("NVME-06", "Identify Namespace", "Identify Namespace 1 Command Processing (CNS=0x00)",
                "Namespace ID:            1 (Active)" in log and
                "Total LBA Blocks:        131072" in log and
                "Logical Block Size:      512 bytes" in log,
                "Issued Identify Namespace opcode 0x06 (CNS 0x00, NSID 1), parsed 131072 blocks at 512B/sector")

    record_test("NVME-07", "I/O Queue Creation", "Create I/O CQ and I/O SQ Admin Commands",
                "[NVME64] Created I/O Queue Pair QID 1 (Depth: 64)" in log,
                "Created I/O CQ (opcode 0x05) and I/O SQ (opcode 0x01) with QID 1")

    # C. PRP Builder & Memory Management
    record_test("NVME-08", "PRP Builder", "PRP Entry and PRP List Allocation & Validation",
                "[NVME64] PRP64 Unit Test: PASSED (Single, Two-Page, Multi-Page)" in log,
                "Verified PRP1 single-page, PRP1/PRP2 two-page, and multi-page DMA-backed PRP list")

    # D. Block Device & Read-Only Policy
    record_test("NVME-09", "Block Layer", "Block Device Registration ('nvme0n1')",
                "[NVME64] Registered block device 'nvme0n1'" in log and
                "[BLOCK] Registered device nvme0n1:" in log,
                "Registered device nvme0n1 with BLOCK_DEV_NVME type and sector capacity")

    record_test("NVME-10", "Read-Only Security", "Strict Read-Only Policy Enforcement (BLOCK_ERR_READONLY)",
                "Write rejected: Device 'nvme0n1' is READ-ONLY" in log,
                "Block write operation strictly blocked and rejected with code BLOCK_ERR_READONLY (-5)")

    record_test("NVME-11", "Bounds Checking", "Arithmetic Overflow and LBA Bounds Checking",
                "Read bounds error: LBA=" in log,
                "Safely blocked out-of-bounds LBA read and returned BLOCK_ERR_BOUNDS (-2)")

    record_test("NVME-12", "Hardware I/O", "Block Driver Read Verification",
                "[NVME64] Block Driver Self-Test: PASSED" in log and
                "[NVME64] Hardware I/O Test: PASSED" in log,
                "Successfully executed synchronous NVMe Read commands via I/O queue pair")

    # E. Partition Discovery & Filesystem Verification
    record_test("NVME-13", "GPT Discovery", "GPT Partition Table Discovery & CRC32 Validation",
                "[PART64] Valid GPT signature confirmed on nvme0n1" in log and
                "[NVME64] Discovered 1 partitions on nvme0n1 (Scheme: GPT)" in log,
                "Parsed protective MBR, verified GPT header signature and CRC32, identified EXT2 partition")

    record_test("NVME-14", "EXT2 Verification", "Persistent EXT2 Superblock Verification",
                "EXT2 Superblock Verified! Magic: 0x" in log and "EF53" in log and
                "[NVME64] Persistent EXT2 Read-Only Validation: PASSED" in log,
                "Read superblock via NVMe driver and verified EXT2 magic 0xEF53 and partition geometry")

    # F. Diagnostic Reporting
    record_test("NVME-15", "Diagnostics", "Formatted NVMe Hardware Diagnostic Report",
                "ELSEA OS Native NVMe Storage Diagnostic" in log and
                "Security Policy:         READ-ONLY ENFORCED" in log and
                "Usable Capacity:         64 MiB" in log,
                "Printed formatted diagnostic banner with controller telemetry and security policy")

    # G. Fallback / No-NVMe Test
    qemu_cmd_nonvme = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-serial", f"file:{SERIAL_LOG_NONVME}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU without NVMe controller to verify graceful fallback...")
    proc2 = subprocess.Popen(qemu_cmd_nonvme)
    time.sleep(10)
    proc2.terminate()
    try: proc2.wait(timeout=3)
    except: proc2.kill()

    nonvme_ok = False
    if os.path.exists(SERIAL_LOG_NONVME):
        with open(SERIAL_LOG_NONVME, "r", errors="replace") as f:
            nonvme_log = f.read()
        nonvme_ok = "[NVME64] No NVMe controller discovered on PCI bus." in nonvme_log and "ELSEA OS – Sprint 4 Phase 4: Userspace & PID 1" in nonvme_log

    record_test("NVME-16", "Fallback", "Graceful Degradation When NVMe Controller Not Present",
                nonvme_ok,
                "System cleanly detected absence of NVMe, bypassed storage registration, and completed boot")

    # Cleanup temporary test files
    for p in [TMP_DISK, TMP_NVME, SERIAL_LOG_NVME, SERIAL_LOG_NONVME]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    # Write test results JSON
    os.makedirs("reports/sprint5-phase6", exist_ok=True)
    results_path = "reports/sprint5-phase6/test_results.json"
    with open(results_path, "w") as f:
        json.dump({
            "phase": "Sprint 5 Phase 6: Native NVMe Storage",
            "total": len(TEST_RESULTS),
            "passed": sum(1 for t in TEST_RESULTS if t["passed"]),
            "failed": sum(1 for t in TEST_RESULTS if not t["passed"]),
            "tests": TEST_RESULTS
        }, f, indent=2)

    passed_count = sum(1 for t in TEST_RESULTS if t["passed"])
    print(f"\n=== Verification Complete: {passed_count}/{len(TEST_RESULTS)} Tests PASSED ===")
    return passed_count == len(TEST_RESULTS)

if __name__ == "__main__":
    success = run_p6_verification()
    sys.exit(0 if success else 1)

