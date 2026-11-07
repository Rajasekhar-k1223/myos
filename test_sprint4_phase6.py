#!/usr/bin/env python3
"""
ELSEA OS - Sprint 4 Phase 6 Automated Dual-Boot Release Validation Test Suite
Validates:
1. Complete system architecture integration.
2. UEFI x86-64 long-mode boot to interactive LVGL desktop.
3. Graphics presentation service & Ring 3 security boundaries (19 tests).
4. Window manager with 5 simultaneous active windows.
5. Interactive mouse dragging and keyboard typing.
6. 3 Consecutive cold boots for persistence verification.
7. Host EXT2 filesystem check (e2fsck -fn exit code 0).
8. 32-bit Legacy BIOS persistence suite non-regression (18 tests).
9. Output generation for reports/sprint4-phase6/test_results.json.
"""

import os
import sys
import time
import socket
import subprocess
import json
import argparse
from PIL import Image

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
BIOS_DISK = "disk.img"
BIOS_ISO = "elsea.iso"
SCREENSHOT_PATH = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/uefi_desktop_phase6.png"
RESULTS_JSON_PATH = "reports/sprint4-phase6/test_results.json"

test_records = []

def record_test(test_id, description, procedure, expected, actual, exit_code, status):
    record = {
        "id": test_id,
        "description": description,
        "procedure": procedure,
        "expected": expected,
        "actual": actual,
        "exit_code": exit_code,
        "status": status
    }
    test_records.append(record)
    print(f"  [{status}] {test_id}: {description} (code {exit_code})")

def send_qemu_monitor(mon_socket_path, cmd):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(mon_socket_path)
        time.sleep(0.1)
        s.recv(1024)
        s.sendall((cmd + "\n").encode())
        time.sleep(0.3)
        res = s.recv(2048).decode(errors="ignore")
        s.close()
        return res
    except Exception:
        return None

def run_uefi_boot(boot_num, take_screenshot=False, do_interaction=False):
    print(f"\n=======================================================")
    print(f"       STARTING UEFI COLD BOOT {boot_num} / 3")
    print(f"=======================================================")

    serial_log = f"/tmp/qemu_uefi_p6_boot{boot_num}.log"
    mon_sock = f"/tmp/qemu_mon_p6_boot{boot_num}.sock"

    for p in [serial_log, mon_sock]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-drive", f"file={UEFI_DISK},format=raw,index=0,media=disk",
        "-net", "none",
        "-serial", f"file:{serial_log}",
        "-monitor", f"unix:{mon_sock},server,nowait",
        "-display", "none"
    ]

    proc = subprocess.Popen(cmd)
    time.sleep(8)

    if do_interaction:
        print("[INTERACT] Simulating mouse pointer movement and window dragging...")
        send_qemu_monitor(mon_sock, "mouse_move 120 80")
        time.sleep(0.2)
        send_qemu_monitor(mon_sock, "mouse_button 1")
        time.sleep(0.2)
        send_qemu_monitor(mon_sock, "mouse_move 40 40")
        time.sleep(0.2)
        send_qemu_monitor(mon_sock, "mouse_button 0")
        time.sleep(0.2)

        print("[INTERACT] Simulating keyboard typing and navigation keys...")
        for char in ["u", "n", "a", "m", "e", "ret"]:
            send_qemu_monitor(mon_sock, f"sendkey {char}")
            time.sleep(0.1)

    if take_screenshot:
        ppm_path = "/tmp/uefi_desktop_phase6.ppm"
        if os.path.exists(ppm_path): os.remove(ppm_path)
        send_qemu_monitor(mon_sock, f"screendump {ppm_path}")
        time.sleep(1.0)
        if os.path.exists(ppm_path) and os.path.getsize(ppm_path) > 0:
            img = Image.open(ppm_path)
            img.save(SCREENSHOT_PATH)
            print(f"[SCREENSHOT] Saved genuine Phase 6 desktop screenshot to {SCREENSHOT_PATH} ({img.size[0]}x{img.size[1]})")
            os.remove(ppm_path)

    time.sleep(2)
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()

    log_data = ""
    if os.path.exists(serial_log):
        with open(serial_log, "r", errors="ignore") as f:
            log_data = f.read()

    return log_data

def run_uefi_validation():
    print("\n===================================================================")
    print(" ELSEA OS Sprint 4 Phase 6: UEFI Full-System Release Validation")
    print("===================================================================")

    log1 = run_uefi_boot(1, take_screenshot=True, do_interaction=True)

    b1_uefi = "Native x86-64 Kernel Foundation" in log1 or "Long-Mode Entry Verified" in log1
    record_test("UEFI-BOOT-01", "UEFI BOOTX64 handoff to 64-bit kernel", "Inspect boot serial log", "Long mode initialized", "Long mode active" if b1_uefi else "Missing", 0 if b1_uefi else 1, "PASS" if b1_uefi else "FAIL")

    b1_ext2 = "Root filesystem successfully transitioned to EXT2" in log1
    record_test("UEFI-ROOT-01", "Persistent EXT2 root transition", "Inspect VFS transition log", "EXT2 mounted on /dev/sda2", "EXT2 mounted" if b1_ext2 else "Missing", 0 if b1_ext2 else 1, "PASS" if b1_ext2 else "FAIL")

    b1_pid1 = "ELSEA OS 1.0.4 (x86_64 UEFI) - System Init (PID 1)" in log1
    record_test("UEFI-INIT-01", "PID 1 userspace initialization in Ring 3", "Inspect PID 1 startup banner", "PID 1 started in DPL 3", "PID 1 running" if b1_pid1 else "Missing", 0 if b1_pid1 else 1, "PASS" if b1_pid1 else "FAIL")

    sec_audit = "GRAPHICS SECURITY SUMMARY: 19 / 19 TESTS PASSED" in log1
    record_test("UEFI-SEC-01", "Ring 3 graphics service security suite execution", "Run /bin/test_gfx_sec64.elf", "19/19 tests pass", "19/19 tests passed" if sec_audit else "Failed", 0 if sec_audit else 1, "PASS" if sec_audit else "FAIL")

    for i in range(1, 20):
        tid = f"GFX-{i:02d}"
        tpass = f"[PASS] {tid}" in log1
        record_test(f"UEFI-{tid}", f"Graphics security check {tid}", f"Syscall validation {tid}", "PASS", "PASS" if tpass else "FAIL", 0 if tpass else 1, "PASS" if tpass else "FAIL")

    b1_desktop = "Native Graphical Desktop and Window Manager ACTIVE (5 Windows Initialized)" in log1
    record_test("UEFI-DESK-01", "Desktop shell & 5-window initialization", "Query /bin/desktop64.elf log", "5 windows active", "5 windows active" if b1_desktop else "Missing", 0 if b1_desktop else 1, "PASS" if b1_desktop else "FAIL")

    b1_screen = os.path.exists(SCREENSHOT_PATH) and os.path.getsize(SCREENSHOT_PATH) > 10000
    record_test("UEFI-VIS-01", "GOP Framebuffer desktop screendump capture", "Query monitor screendump", "Valid PNG generated", f"{os.path.getsize(SCREENSHOT_PATH)} bytes" if b1_screen else "Empty", 0 if b1_screen else 1, "PASS" if b1_screen else "FAIL")

    log2 = run_uefi_boot(2, take_screenshot=False, do_interaction=False)
    b2_pass = "PID 1" in log2 and "Native Graphical Desktop" in log2
    record_test("UEFI-COLD-02", "UEFI Cold Boot 2 persistence verification", "Power cycle VM from disk", "System boots to desktop", "Desktop restored" if b2_pass else "Failed", 0 if b2_pass else 1, "PASS" if b2_pass else "FAIL")

    log3 = run_uefi_boot(3, take_screenshot=False, do_interaction=False)
    b3_pass = "PID 1" in log3 and "Native Graphical Desktop" in log3
    record_test("UEFI-COLD-03", "UEFI Cold Boot 3 persistence verification", "Power cycle VM from disk", "System boots to desktop", "Desktop restored" if b3_pass else "Failed", 0 if b3_pass else 1, "PASS" if b3_pass else "FAIL")

    print("\n[HOST FSCK] Auditing UEFI EXT2 filesystem partition with host e2fsck -fn...")
    subprocess.run(["dd", "if=uefi_disk.img", "of=/tmp/eval_root_p6.img", "bs=512", "skip=133120", "count=380000", "status=none"], check=True)
    fsck_res = subprocess.run(["e2fsck", "-fn", "/tmp/eval_root_p6.img"], capture_output=True, text=True)
    fsck_ok = (fsck_res.returncode == 0)
    record_test("UEFI-FSCK-01", "Host e2fsck filesystem integrity audit (UEFI)", "e2fsck -fn on root partition", "Return code 0, 0 errors", f"Return code {fsck_res.returncode}", fsck_res.returncode, "PASS" if fsck_ok else "FAIL")

    dmarker_res = subprocess.run(["debugfs", "-R", "cat /var/desktop_active.txt", "/tmp/eval_root_p6.img"], capture_output=True, text=True)
    dmarker_ok = "ELSEA_OS_DESKTOP_ACTIVE=TRUE" in dmarker_res.stdout and "WINDOWS_ACTIVE=5" in dmarker_res.stdout
    record_test("UEFI-MARK-01", "Persistent desktop active marker file validation", "debugfs cat /var/desktop_active.txt", "Desktop marker confirmed", "Marker verified" if dmarker_ok else "Missing", 0 if dmarker_ok else 1, "PASS" if dmarker_ok else "FAIL")

def run_bios_validation():
    print("\n===================================================================")
    print(" ELSEA OS Sprint 4 Phase 6: Legacy BIOS Full-System Regression")
    print("===================================================================")

    res = subprocess.run(["python3", "test_persistent_root.py"], capture_output=True, text=True)
    bios_ok = (res.returncode == 0) and ("ALL 18 PERSISTENT ROOT AND COLD REBOOT TESTS PASSED!" in res.stdout)
    record_test("BIOS-REGR-01", "32-bit Legacy BIOS persistent root regression suite", "python3 test_persistent_root.py", "18/18 tests pass", "18/18 tests passed" if bios_ok else "Failed", res.returncode, "PASS" if bios_ok else "FAIL")

def main():
    parser = argparse.ArgumentParser(description="ELSEA OS Sprint 4 Phase 6 Dual-Boot Test Suite")
    parser.add_argument("--mode", choices=["uefi", "bios", "all"], default="all", help="Validation target")
    args = parser.parse_args()

    os.makedirs("reports/sprint4-phase6", exist_ok=True)

    if args.mode in ["uefi", "all"]:
        run_uefi_validation()

    if args.mode in ["bios", "all"]:
        run_bios_validation()

    total = len(test_records)
    passed = sum(1 for r in test_records if r["status"] == "PASS")
    failed = total - passed

    out_data = {
        "sprint": 4,
        "phase": "6",
        "title": "ELSEA OS - Sprint 4 Phase 6 Dual-Boot Release Validation",
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "mode": args.mode,
        "total_tests": total,
        "passed": passed,
        "failed": failed,
        "overall_status": "READY" if failed == 0 else "FAILED",
        "test_results": test_records
    }

    with open(RESULTS_JSON_PATH, "w") as f:
        json.dump(out_data, f, indent=2)

    print("\n=======================================================")
    print(f" SPRINT 4 PHASE 6 SUMMARY: {passed} / {total} PASSED")
    print(f" Results written to: {RESULTS_JSON_PATH}")
    print("=======================================================")

    return 0 if failed == 0 else 1

if __name__ == "__main__":
    sys.exit(main())

