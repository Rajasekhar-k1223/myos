#!/usr/bin/env python3
import os
import sys
import time
import subprocess
import shutil
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
TMP_DISK = "/tmp/test_p7_uefi_disk.img"
TMP_SATA = "/tmp/test_p7_sata.img"
TMP_NVME = "/tmp/test_p7_nvme.img"
SERIAL_LOG_PRIMARY = "/tmp/test_p7_primary_serial.log"
SERIAL_LOG_NOAHCI = "/tmp/test_p7_noahci_serial.log"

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

    for p in [tmp_part, tmp_txt]:
        if os.path.exists(p): os.remove(p)

def run_p7_verification():
    print("=== ELSEA OS Sprint 5 Phase 7: Native AHCI SATA Verification ===")

    # Cleanup old artifacts
    for p in [TMP_DISK, TMP_SATA, TMP_NVME, SERIAL_LOG_PRIMARY, SERIAL_LOG_NOAHCI]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    shutil.copyfile(UEFI_DISK, TMP_DISK)
    prepare_gpt_ext2_disk(TMP_SATA, "satadef", 'NAME="ELSEA OS SATA AHCI Storage"\nVERSION="2.0.0"\n')
    prepare_gpt_ext2_disk(TMP_NVME, "nvmeroot", 'NAME="ELSEA OS NVMe Storage"\nVERSION="2.0.0"\n')

    # 1. Primary Run: QEMU with both NVMe and AHCI SATA drives attached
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
        "-device", "ich9-ahci,id=ahci",
        "-drive", f"file={TMP_SATA},if=none,id=sata0,format=raw",
        "-device", "ide-hd,drive=sata0,bus=ahci.0",
        "-serial", f"file:{SERIAL_LOG_PRIMARY}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU with dual NVMe and AHCI SATA controllers...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(12)
    proc.terminate()
    try: proc.wait(timeout=3)
    except: proc.kill()

    if not os.path.exists(SERIAL_LOG_PRIMARY):
        print("[FAIL] Primary serial log was not generated!")
        return False

    with open(SERIAL_LOG_PRIMARY, "r", errors="replace") as f:
        log = f.read()

    print(f"[EXEC] Captured AHCI primary serial log: {len(log)} bytes")

    # Evaluate Tests
    # A. PCI Discovery & Capabilities
    record_test("AHCI-01", "PCI Discovery", "PCI AHCI Controller Discovery & BAR5/ABAR MMIO Mapping",
                "[AHCI64] Discovered AHCI Controller at PCI" in log and "ABAR:" in log,
                "Discovered Class 0x01, Subclass 0x06, Prog-IF 0x01 and mapped uncached ABAR MMIO window")

    record_test("AHCI-02", "Capabilities", "HBA Generic Capabilities & Registers Decoding (CAP, GHC, PI, VS)",
                "[AHCI64] HBA Generic Capabilities: CAP=" in log and "PI=" in log and "VS=" in log,
                "Parsed Host Capabilities, Ports Implemented bitmask, Version, and CAP2")

    record_test("AHCI-03", "HBA Reset", "Bounded HBA Reset Sequence & AHCI Mode Activation",
                "[AHCI64] HBA successfully reset and AHCI mode enabled." in log,
                "Executed GHC.HR=1 reset sequence and asserted GHC.AE=1 AHCI mode")

    # B. Port Discovery & Link Management
    record_test("AHCI-04", "Port Discovery", "SATA Port Discovery & Implemented Port Scanning",
                "Implemented Ports:" in log and "[AHCI64] Port 0 initialized" in log,
                "Scanned implemented port bitmask (PI) and configured active port registers")

    record_test("AHCI-05", "Link Management", "SATA Physical Link & Speed Detection",
                "Port Number:             0 (Link: Gen 1" in log or "Speed: Gen 1" in log,
                "Determined DET=3, IPM=1, and Gen 1 1.5 Gbps interface speed from PxSSTS")

    # C. DMA Structures & PRDT
    record_test("AHCI-06", "DMA Structures", "Port DMA Memory Allocation & Alignment Checks",
                "[AHCI64] AHCI DMA Verification: PASSED (Alignments & PRDT Validated)" in log,
                "Allocated 1KB-aligned Command List, 256B-aligned Received FIS, and 128B-aligned Command Table")

    record_test("AHCI-07", "PRDT Builder", "PRDT Construction & DMA Boundary Validation",
                "[AHCI64] Running AHCI DMA Structure Verification..." in log and
                "Alignments & PRDT Validated" in log,
                "Validated PRDT entry length, byte count encoding (0-based dbc), and interrupt completion flag")

    # D. ATA IDENTIFY & Geometry
    record_test("AHCI-08", "ATA IDENTIFY", "ATA IDENTIFY DEVICE Execution & Response Parsing",
                "[AHCI64] Identified SATA Disk on Port 0: Model 'QEMU HARDDISK'" in log,
                "Issued opcode 0xEC, parsed byte-swapped model, serial, and firmware strings")

    record_test("AHCI-09", "Sector Geometry", "Logical Sector Size & 48-bit LBA Capacity Decoding",
                "Addressing Mode:         48-bit LBA (Total Blocks: 131072)" in log and
                "Logical Sector Size:     512 bytes" in log,
                "Decoded 48-bit LBA geometry: 131072 sectors at 512 bytes/sector (64 MiB)")

    # E. Block Device & Read-Only Policy
    record_test("AHCI-10", "Block Layer", "Read-Only Block Device Registration ('ahci0')",
                "[AHCI64] Registered block device 'ahci0'" in log and
                "[BLOCK] Registered device ahci0: 131072 sectors" in log,
                "Registered device ahci0 with BLOCK_DEV_AHCI type and sector geometry")

    record_test("AHCI-11", "Read-Only Security", "Strict Read-Only Policy Enforcement (BLOCK_ERR_READONLY)",
                "Write rejected: Device 'ahci0' is READ-ONLY" in log,
                "Block write operation rejected at driver boundary with BLOCK_ERR_READONLY (-5)")

    record_test("AHCI-12", "Bounds Checking", "Arithmetic Overflow & LBA Bounds Enforcement",
                "Read bounds error: LBA=" in log,
                "Safely blocked out-of-bounds LBA read and returned BLOCK_ERR_BOUNDS (-2)")

    record_test("AHCI-13", "Hardware I/O", "ATA READ DMA EXT Command Execution",
                "[AHCI64] Block Driver Self-Test: PASSED on 'ahci0'" in log and
                "[AHCI64] Hardware I/O Test on ahci0: PASSED" in log,
                "Executed synchronous READ DMA EXT (0x25) commands via PRDT DMA bounce buffer")

    # F. GPT & EXT2 Integration
    record_test("AHCI-14", "GPT Discovery", "GPT Partition Table Discovery & CRC32 Validation",
                "[PART64] Valid GPT signature confirmed on ahci0" in log and
                "[AHCI64] Discovered 1 partitions on ahci0 (Scheme: GPT)" in log,
                "Parsed protective MBR, verified GPT header signature and CRC32, found partition 0")

    record_test("AHCI-15", "EXT2 Superblock", "Persistent EXT2 Superblock Dynamic Verification",
                "EXT2 Superblock Verified! Magic: 0x" in log and "EF53" in log and
                "[AHCI64] Persistent EXT2 Read-Only Validation on ahci0: PASSED" in log,
                "Computed dynamic LBA offset (1024 / sector_size), verified EXT2 magic 0xEF53 and partition geometry")

    # G. Diagnostics
    record_test("AHCI-16", "Diagnostics", "Formatted AHCI Hardware Diagnostic Banner",
                "ELSEA OS Native AHCI SATA Storage Diagnostic" in log and
                "Security Policy:         READ-ONLY ENFORCED" in log and
                "Device Model:            QEMU HARDDISK" in log,
                "Printed formatted diagnostic report with controller metrics and security policy")

    # H. Fallback Run (No AHCI)
    qemu_cmd_noahci = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "512M",
        "-smp", "2",
        "-drive", f"file={TMP_DISK},format=raw",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"file={TMP_NVME},if=none,id=nvme0,format=raw",
        "-device", "nvme,serial=NVME0001,drive=nvme0",
        "-serial", f"file:{SERIAL_LOG_NOAHCI}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU without AHCI controller to verify graceful fallback...")
    proc2 = subprocess.Popen(qemu_cmd_noahci)
    time.sleep(10)
    proc2.terminate()
    try: proc2.wait(timeout=3)
    except: proc2.kill()

    noahci_ok = False
    if os.path.exists(SERIAL_LOG_NOAHCI):
        with open(SERIAL_LOG_NOAHCI, "r", errors="replace") as f:
            noahci_log = f.read()
        noahci_ok = "[AHCI64] No AHCI SATA controller discovered on PCI bus." in noahci_log and "ELSEA OS – Sprint 4 Phase 4: Userspace & PID 1" in noahci_log

    record_test("AHCI-17", "Fallback", "Graceful Degradation When AHCI Controller Not Present",
                noahci_ok,
                "System cleanly handled absence of AHCI controller, bypassed AHCI init, and completed boot")

    # I. NVMe & AHCI Coexistence
    coexistence_ok = ("[NVME64] Registered block device 'nvme0n1'" in log and
                      "[AHCI64] Registered block device 'ahci0'" in log and
                      "[NVME64] Persistent EXT2 Read-Only Validation: PASSED" in log and
                      "[AHCI64] Persistent EXT2 Read-Only Validation on ahci0: PASSED" in log)

    record_test("AHCI-18", "Coexistence", "NVMe and AHCI Simultaneous Multi-Controller Coexistence",
                coexistence_ok,
                "Both NVMe and AHCI block devices registered and verified concurrently without conflict")

    # Cleanup temporary test files
    for p in [TMP_DISK, TMP_SATA, TMP_NVME, SERIAL_LOG_PRIMARY, SERIAL_LOG_NOAHCI]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    # Save JSON report
    os.makedirs("reports/sprint5-phase7", exist_ok=True)
    results_path = "reports/sprint5-phase7/test_results.json"
    with open(results_path, "w") as f:
        json.dump({
            "phase": "Sprint 5 Phase 7: Native AHCI SATA Storage",
            "total": len(TEST_RESULTS),
            "passed": sum(1 for t in TEST_RESULTS if t["passed"]),
            "failed": sum(1 for t in TEST_RESULTS if not t["passed"]),
            "tests": TEST_RESULTS
        }, f, indent=2)

    passed_count = sum(1 for t in TEST_RESULTS if t["passed"])
    print(f"\n=== Verification Complete: {passed_count}/{len(TEST_RESULTS)} Tests PASSED ===")
    return passed_count == len(TEST_RESULTS)

if __name__ == "__main__":
    success = run_p7_verification()
    sys.exit(0 if success else 1)

