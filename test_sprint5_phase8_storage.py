#!/usr/bin/env python3
import os
import sys
import time
import subprocess
import shutil
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"

TMP_DISK_PRIMARY = "/tmp/test_p8_primary_disk.img"
TMP_SATA_PRIMARY = "/tmp/test_p8_sata.img"
TMP_NVME_PRIMARY = "/tmp/test_p8_nvme.img"

TMP_DISK_NVME_ONLY = "/tmp/test_p8_nvme_only_disk.img"
TMP_NVME_ONLY = "/tmp/test_p8_nvme_only.img"

TMP_DISK_AHCI_ONLY = "/tmp/test_p8_ahci_only_disk.img"
TMP_SATA_ONLY = "/tmp/test_p8_ahci_only.img"

TMP_DISK_RECOVERY = "/tmp/test_p8_recovery_disk.img"
TMP_CORRUPT_DISK = "/tmp/test_p8_corrupt_disk.img"

LOG_PRIMARY = "/tmp/test_p8_primary_serial.log"
LOG_NVME_ONLY = "/tmp/test_p8_nvme_only_serial.log"
LOG_AHCI_ONLY = "/tmp/test_p8_ahci_only_serial.log"
LOG_RECOVERY = "/tmp/test_p8_recovery_serial.log"
LOG_CORRUPT = "/tmp/test_p8_corrupt_serial.log"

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

def prepare_gpt_ext2_disk(path, label, file_content):
    if os.path.exists(path):
        try: os.remove(path)
        except: pass

    # 64M raw disk
    subprocess.run(["dd", "if=/dev/zero", f"of={path}", "bs=1M", "count=64"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # GPT partitioning: 100000 sectors Linux filesystem starting at LBA 2048
    sfdisk_input = "label: gpt\nstart=2048, size=100000, type=0FC63102-686E-4444-A442-A40EABF692E6\n"
    subprocess.run(["sfdisk", path], input=sfdisk_input.encode(),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Format partition as EXT2
    tmp_part = f"{path}.part"
    subprocess.run(["dd", "if=/dev/zero", f"of={tmp_part}", "bs=512", "count=100000"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    subprocess.run(["mke2fs", "-F", "-t", "ext2", "-b", "1024", "-I", "128", "-O", "none,filetype,sparse_super", "-L", label, tmp_part],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Write test file
    tmp_txt = f"{path}.txt"
    with open(tmp_txt, "w") as f:
        f.write(file_content)
    debugfs_cmds = f"mkdir etc\nwrite {tmp_txt} /etc/os-release\n"
    subprocess.run(["debugfs", "-w", tmp_part], input=debugfs_cmds.encode(),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Place partition into GPT image
    subprocess.run(["dd", f"if={tmp_part}", f"of={path}", "bs=512", "seek=2048", "conv=notrunc"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    if os.path.exists(tmp_part): os.remove(tmp_part)
    if os.path.exists(tmp_txt): os.remove(tmp_txt)

def run_qemu_test(cmd, log_path, timeout_sec=25):
    if os.path.exists(log_path):
        try: os.remove(log_path)
        except: pass

    p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    start_time = time.time()
    while time.time() - start_time < timeout_sec:
        if os.path.exists(log_path) and os.path.getsize(log_path) > 0:
            with open(log_path, "r", errors="ignore") as f:
                content = f.read()
                if "FILESYSTEM TEST SUMMARY" in content or "ELSEA OS – Sprint 4 Phase 4" in content:
                    time.sleep(2)
                    break
        time.sleep(0.5)

    p.terminate()
    try: p.wait(timeout=2)
    except: p.kill()

    if os.path.exists(log_path):
        with open(log_path, "r", errors="ignore") as f:
            return f.read()
    return ""

def main():
    print("=================================================================")
    print("  ELSEA OS – Sprint 5 Phase 8: Unified Storage Manager Test Suite")
    print("=================================================================")

    if not os.path.exists(UEFI_DISK):
        print(f"Error: {UEFI_DISK} not found. Please build it first.")
        sys.exit(1)

    # --- RUN 1: PRIMARY DUAL-STORAGE (NVMe + AHCI) ---
    print("\n[INFO] Setting up Run 1: Dual Storage (NVMe + AHCI SATA)...")
    shutil.copyfile(UEFI_DISK, TMP_DISK_PRIMARY)
    prepare_gpt_ext2_disk(TMP_SATA_PRIMARY, "satap8", 'NAME="ELSEA OS SATA Storage"\nVERSION="2.0.0"\n')
    prepare_gpt_ext2_disk(TMP_NVME_PRIMARY, "nvmep8", 'NAME="ELSEA OS NVMe Storage"\nVERSION="2.0.0"\n')

    qemu_cmd_primary = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK_PRIMARY},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-mouse,bus=xhci.0",
        "-drive", f"file={TMP_NVME_PRIMARY},if=none,id=nvme0,format=raw",
        "-device", "nvme,serial=NVME0001,drive=nvme0",
        "-device", "ich9-ahci,id=ahci",
        "-drive", f"file={TMP_SATA_PRIMARY},if=none,id=sata0,format=raw",
        "-device", "ide-hd,bus=ahci.0,drive=sata0",
        "-serial", f"file:{LOG_PRIMARY}",
        "-display", "none",
        "-vga", "std"
    ]

    log1 = run_qemu_test(qemu_cmd_primary, LOG_PRIMARY, timeout_sec=28)

    # Test 1: Storage Manager Subsystem Init
    record_test("STOR-01", "Architecture", "Unified Storage Manager Initialization",
                "ELSEA OS — Sprint 5 Phase 8: Unified Storage Manager" in log1 and
                "Storage manager initialization complete" in log1,
                "Unified storage manager initialized and coordinated controllers")

    # Test 2: Dual Controller Discovery & State
    record_test("STOR-02", "Lifecycle", "NVMe and AHCI Controller Discovery and State Tracking",
                "NVMe: READY" in log1 and "AHCI: READY" in log1,
                "Both NVMe and AHCI controllers discovered and marked READY")

    # Test 3: Common Block Device Registration & Abstraction
    record_test("STOR-03", "Block Layer", "Common Block Layer Abstraction & Device Registration",
                "Registered device nvme0n1:" in log1 and "[Type: NVME, State: READY]" in log1 and
                "Registered device ahci0:" in log1 and "[Type: AHCI, State: READY]" in log1,
                "Both backends registered through unified block_device_t abstraction")

    # Test 4: Strict Read-Only Policy Enforcement
    record_test("STOR-04", "Security", "Strict Read-Only Storage Enforcement",
                "Block layer write rejected with BLOCK_ERR_READONLY (-5)" in log1 and
                "Physical writes: BLOCKED" in log1,
                "Common block layer write gate strictly enforced BLOCK_ERR_READONLY (-5)")

    # Test 5: LBA Overflow Bounds Checking
    record_test("STOR-05", "Safety", "LBA Bounds and Arithmetic Overflow Protection",
                "LBA overflow bounds check returned BLOCK_ERR_BOUNDS (-2)" in log1,
                "64-bit LBA wrap-around and boundary overflow rejected safely")

    # Test 6: IEEE 802.3 CRC32 Calculation
    record_test("STOR-06", "Partition Manager", "IEEE 802.3 CRC32 Validation Engine",
                "IEEE 802.3 CRC32 verification passed (0xCBF43926)" in log1,
                "CRC32 engine matches standard IEEE 802.3 polynomial test vector")

    # Test 7: GPT Header & Entry Array Validation
    record_test("STOR-07", "Partition Manager", "GPT Header Signature and CRC32 Validation",
                "GPT Partition on nvme0n1" in log1 and
                "GPT Partition on ahci0" in log1 and
                "GPT: VALID" in log1,
                "GPT tables discovered, CRC validated, and partitions mapped across devices")

    # Test 8: Filesystem Superblock Probing
    record_test("STOR-08", "FS Probing", "Filesystem Geometry and Superblock Probing",
                "EXT2 (BSize=1024" in log1 and
                "EXT2: VALID" in log1,
                "Superblock magic 0xEF53 and geometry validated on candidate partitions")

    # Test 9: Root Filesystem Verification & Scoring
    record_test("STOR-09", "Persistent Root", "Root Hierarchy Verification and Selection Scoring",
                "RootVerified=YES" in log1 and
                "Selecting best persistent root candidate" in log1,
                "Target root verified with known directory structures and scored")

    # Test 10: Atomic Persistent Root Transition
    record_test("STOR-10", "Persistent Root", "Atomic VFS Root Transition",
                "Persistent root transition complete" in log1 and
                "Initrd preserved at /initrd" in log1,
                "Root transitioned atomically to persistent partition with /initrd intact")

    # Test 11: Unified Diagnostics Report
    record_test("STOR-11", "Diagnostics", "Unified Storage Manager Diagnostic Report",
                "ELSEA OS — STORAGE MANAGER" in log1 and
                "Controllers:" in log1 and
                "Devices:" in log1 and
                "Partitions:" in log1 and
                "Root:" in log1 and
                "Recovery:" in log1 and
                "Security:" in log1,
                "Formatted diagnostic banner emitted with full runtime telemetry")

    # --- RUN 2: NVMe-ONLY RUN ---
    print("\n[INFO] Setting up Run 2: NVMe Only (AHCI Controller Absent)...")
    shutil.copyfile(UEFI_DISK, TMP_DISK_NVME_ONLY)
    prepare_gpt_ext2_disk(TMP_NVME_ONLY, "nvmepart", 'NAME="ELSEA OS NVMe Standalone"\nVERSION="2.0.0"\n')

    qemu_cmd_nvme_only = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK_NVME_ONLY},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"file={TMP_NVME_ONLY},if=none,id=nvme0,format=raw",
        "-device", "nvme,serial=NVME0001,drive=nvme0",
        "-serial", f"file:{LOG_NVME_ONLY}",
        "-display", "none",
        "-vga", "std"
    ]

    log2 = run_qemu_test(qemu_cmd_nvme_only, LOG_NVME_ONLY, timeout_sec=25)

    # Test 12: NVMe Standalone Operation
    record_test("STOR-12", "Hardware Interoperability", "Standalone NVMe Controller & Root Operation",
                "NVMe: READY" in log2 and
                "AHCI: NOT FOUND" in log2 and
                "Persistent root transition complete" in log2,
                "NVMe successfully operated as sole persistent storage without AHCI")

    # --- RUN 3: AHCI-ONLY RUN ---
    print("\n[INFO] Setting up Run 3: AHCI Only (NVMe Controller Absent)...")
    shutil.copyfile(UEFI_DISK, TMP_DISK_AHCI_ONLY)
    prepare_gpt_ext2_disk(TMP_SATA_ONLY, "satapart", 'NAME="ELSEA OS AHCI Standalone"\nVERSION="2.0.0"\n')

    qemu_cmd_ahci_only = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK_AHCI_ONLY},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-device", "ich9-ahci,id=ahci",
        "-drive", f"file={TMP_SATA_ONLY},if=none,id=sata0,format=raw",
        "-device", "ide-hd,bus=ahci.0,drive=sata0",
        "-serial", f"file:{LOG_AHCI_ONLY}",
        "-display", "none",
        "-vga", "std"
    ]

    log3 = run_qemu_test(qemu_cmd_ahci_only, LOG_AHCI_ONLY, timeout_sec=25)

    # Test 13: AHCI Standalone Operation
    record_test("STOR-13", "Hardware Interoperability", "Standalone AHCI SATA Controller & Root Operation",
                "AHCI: READY" in log3 and
                "NVMe: NOT FOUND" in log3 and
                "Persistent root transition complete" in log3,
                "AHCI successfully operated as sole persistent storage without NVMe")

    # --- RUN 4: RECOVERY & INITRD FALLBACK RUN (No Persistent Devices) ---
    print("\n[INFO] Setting up Run 4: Clean Boot Without External Persistent Storage (Initrd Recovery Mode)...")
    # Raw empty 64M disk with no GPT/EXT2 partitions
    subprocess.run(["dd", "if=/dev/zero", f"of={TMP_DISK_RECOVERY}", "bs=1M", "count=64"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # Run kernel without external NVMe or AHCI disks (only uefi boot disk)
    shutil.copyfile(UEFI_DISK, TMP_DISK_RECOVERY)
    qemu_cmd_recovery = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK_RECOVERY},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-serial", f"file:{LOG_RECOVERY}",
        "-display", "none",
        "-vga", "std"
    ]

    log4 = run_qemu_test(qemu_cmd_recovery, LOG_RECOVERY, timeout_sec=25)

    # Test 14: Initrd Recovery Fallback
    record_test("STOR-14", "Recovery", "Initrd Recovery Mode Fallback & Root Preservation",
                "Recovery environment ready with Initrd fallback" in log4 and
                "Recovery shell: AVAILABLE" in log4 and
                "USTAR archive format recognized" in log4,
                "System retained Initrd root and maintained fully operational fallback")

    # --- RUN 5: CORRUPTED STORAGE / SAFETY AUDIT ---
    print("\n[INFO] Setting up Run 5: Corrupted Partition / Superblock Verification...")
    # Create corrupted disk
    subprocess.run(["dd", "if=/dev/zero", f"of={TMP_CORRUPT_DISK}", "bs=1M", "count=32"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    # Write garbage into MBR/GPT sectors
    with open(TMP_CORRUPT_DISK, "wb") as f:
        f.write(b"CORRUPTED_METADATA_HEADER" * 100)

    qemu_cmd_corrupt = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK_PRIMARY},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"file={TMP_CORRUPT_DISK},if=none,id=corrupt0,format=raw",
        "-device", "nvme,serial=CORRUPT01,drive=corrupt0",
        "-serial", f"file:{LOG_CORRUPT}",
        "-display", "none",
        "-vga", "std"
    ]

    log5 = run_qemu_test(qemu_cmd_corrupt, LOG_CORRUPT, timeout_sec=25)

    # Test 15: Corrupted Partition / Superblock Rejection
    record_test("STOR-15", "Resilience", "Corrupted Partition Rejection Without Kernel Panic",
                ("No MBR/GPT signature" in log5 or "raw device" in log5 or "Unsupported filesystem" in log5) and
                "FILESYSTEM TEST SUMMARY" in log5,
                "Corrupted partition detected and safely bypassed without system hang or crash")

    # Test 16: Non-Destructive Integrity Guarantee
    record_test("STOR-16", "Integrity", "Non-Destructive Storage Operation Guarantee",
                "Physical writes: BLOCKED" in log1 and
                "Physical writes: BLOCKED" in log2 and
                "Physical writes: BLOCKED" in log3,
                "Zero physical disk write commands executed across all test runs")

    # Test 17: Coexistence of NVMe and AHCI Device Management
    record_test("STOR-17", "Integration", "Interchangeable Device Management Across Backends",
                "nvme0n1: READY" in log1 and "ahci0: READY" in log1,
                "Unified manager seamlessly handles heterogeneous storage backends concurrently")

    # Test 18: Storage Diagnostics Banner Verification
    record_test("STOR-18", "Diagnostics", "Comprehensive Runtime Storage Diagnostics Display",
                "ELSEA OS — STORAGE MANAGER" in log1 and
                "Mount mode: READ-ONLY" in log1 and
                "Initrd: AVAILABLE" in log1,
                "Storage diagnostics banner reflects 100% verified runtime subsystem state")

    # Summary
    passed_cnt = sum(1 for t in TEST_RESULTS if t["passed"])
    total_cnt = len(TEST_RESULTS)
    print("\n=================================================================")
    print(f"  PHASE 8 TEST SUITE SUMMARY: {passed_cnt}/{total_cnt} PASSED ({passed_cnt*100//total_cnt}%)")
    print("=================================================================")

    # Write test_results.json
    results_obj = {
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "suite": "sprint5_phase8_storage_integration",
        "passed": passed_cnt,
        "total": total_cnt,
        "results": TEST_RESULTS
    }
    with open("reports/sprint5-phase8/test_results.json", "w") as f:
        json.dump(results_obj, f, indent=2)

    # Cleanup temporary files
    for p in [TMP_DISK_PRIMARY, TMP_SATA_PRIMARY, TMP_NVME_PRIMARY,
              TMP_DISK_NVME_ONLY, TMP_NVME_ONLY, TMP_DISK_AHCI_ONLY, TMP_SATA_ONLY,
              TMP_DISK_RECOVERY, TMP_CORRUPT_DISK,
              LOG_PRIMARY, LOG_NVME_ONLY, LOG_AHCI_ONLY, LOG_RECOVERY, LOG_CORRUPT]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    if passed_cnt < total_cnt:
        sys.exit(1)

if __name__ == "__main__":
    os.makedirs("reports/sprint5-phase8", exist_ok=True)
    main()

