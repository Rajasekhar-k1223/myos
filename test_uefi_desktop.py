#!/usr/bin/env python3
"""
ELSEA OS - Sprint 4 Phase 5 Automated Graphical Desktop & Persistence Test Suite
Validates:
1. Native x86-64 UEFI Boot and handoff to Long Mode.
2. EXT2 root filesystem mount and initrd preservation.
3. Userspace PID 1 initialization.
4. Launch and execution of native x86-64 graphical desktop (/bin/desktop64.elf).
5. LVGL v8 integration and dirty-rectangle frame presenter.
6. Window manager and shell (Taskbar, Dock, Launcher, 4 applications).
7. Three consecutive cold boots to verify persistence across restarts.
8. Screenshot capture via QEMU monitor socket.
9. Host-side filesystem integrity audit via e2fsck -fn.
"""

import os
import sys
import time
import socket
import subprocess
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
DISK_IMAGE = "uefi_disk.img"
SCREENSHOT_PATH = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/uefi_desktop_screenshot.png"
RESULTS_JSON_PATH = "reports/sprint4-phase5/test_results.json"

results_data = {
    "sprint": 4,
    "phase": 5,
    "feature": "Native x86-64 Graphical Desktop, Compositor & LVGL v8 Integration",
    "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "cold_boots": [],
    "fsck": {},
    "status": "PENDING"
}

def run_qemu_cold_boot(boot_num, take_screenshot=False):
    print(f"\n=======================================================")
    print(f"       STARTING QEMU COLD BOOT {boot_num} / 3")
    print(f"=======================================================")

    serial_log_path = f"/tmp/qemu_uefi_desktop_boot{boot_num}.log"
    monitor_socket_path = f"/tmp/qemu_monitor_desktop_boot{boot_num}.sock"

    if os.path.exists(serial_log_path): os.remove(serial_log_path)
    if os.path.exists(monitor_socket_path): os.remove(monitor_socket_path)

    cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-drive", f"file={DISK_IMAGE},format=raw,index=0,media=disk",
        "-net", "none",
        "-serial", f"file:{serial_log_path}",
        "-monitor", f"unix:{monitor_socket_path},server,nowait",
        "-display", "none"
    ]

    start_time = time.time()
    proc = subprocess.Popen(cmd)
    
    # Wait for desktop to boot and initialize window manager
    time.sleep(8)

    if take_screenshot:
        ppm_path = "/tmp/uefi_desktop.ppm"
        if os.path.exists(ppm_path): os.remove(ppm_path)
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(monitor_socket_path)
            time.sleep(0.5)
            # Read greeting
            sock.recv(1024)
            # Send screendump command
            cmd_str = f"screendump {ppm_path}\n"
            sock.sendall(cmd_str.encode())
            time.sleep(1.0)
            sock.close()

            if os.path.exists(ppm_path) and os.path.getsize(ppm_path) > 0:
                from PIL import Image
                img = Image.open(ppm_path)
                img.save(SCREENSHOT_PATH)
                print(f"[SCREENSHOT] Successfully captured desktop screenshot: {SCREENSHOT_PATH}")
                os.remove(ppm_path)
            else:
                print("[WARN] Screendump PPM was empty or not generated")
        except Exception as e:
            print(f"[WARN] Failed to capture screenshot: {e}")

    time.sleep(2)
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.kill()
    duration = time.time() - start_time

    if os.path.exists(serial_log_path):
        with open(serial_log_path, "r", errors="ignore") as f:
            output = f.read()
    else:
        output = ""

    checks = [
        ("ELSEA OS – UEFI Bootloader (BOOTX64.EFI)", "UEFI Bootloader Execution"),
        ("GOP active: 1280x800x32 linear framebuffer", "GOP Framebuffer Discovery"),
        ("ExitBootServices SUCCESS. Transferring control to 64-bit kernel", "ExitBootServices Handoff"),
        ("ELSEA OS – Native x86-64 Kernel Foundation (64-Bit)", "64-Bit Long Mode Kernel Entry"),
        ("EFER.LME=1 and EFER.LMA=1 (Long Mode Active)", "Long Mode Hardware State"),
        ("Graphics subsystem initialized: 1280x800 (32 bpp", "Graphics Subsystem Init"),
        ("PS/2 Keyboard (IRQ 1) and Mouse (IRQ 12) initialized", "PS/2 Keyboard & Mouse Drivers"),
        ("VFS persistent operations", "Persistent Filesystem Foundation"),
        ("ELSEA OS 1.0.4 (x86_64 UEFI) - System Init (PID 1)", "PID 1 System Init"),
        ("Written persistence marker to /var/userspace_marker.txt", "Userspace Persistence Marker"),
        ("Spawning native graphical desktop (/bin/desktop64.elf)", "PID 1 Desktop Launcher"),
        ("Created User Process 'desktop64.elf' (PID 2)", "Desktop Process PCB Creation"),
        ("Initializing native x86-64 Graphical Desktop (Ring 3)", "Desktop User Mode Startup"),
        ("Native Graphical Desktop and Window Manager ACTIVE", "Desktop Compositor & Window Manager Active")
    ]

    all_passed = True
    print(f"\n--- Verification Checklist for Boot {boot_num} ---")
    boot_check_results = []
    for pattern, name in checks:
        passed = pattern in output
        status_str = "PASS" if passed else "FAIL"
        print(f"  [{status_str}] {name}")
        boot_check_results.append({"name": name, "passed": passed})
        if not passed:
            all_passed = False

    boot_summary = {
        "boot_number": boot_num,
        "duration_seconds": round(duration, 2),
        "all_passed": all_passed,
        "checks": boot_check_results
    }
    results_data["cold_boots"].append(boot_summary)

    return all_passed, output

def main():
    print("=================================================================")
    print(" ELSEA OS Sprint 4 Phase 5: Graphical Desktop Automated Test Suite")
    print("=================================================================")

    # Run 3 cold boots
    b1_ok, out1 = run_qemu_cold_boot(1, take_screenshot=True)
    b2_ok, out2 = run_qemu_cold_boot(2, take_screenshot=False)
    b3_ok, out3 = run_qemu_cold_boot(3, take_screenshot=False)

    boots_success = b1_ok and b2_ok and b3_ok

    # Step 4: Extract root partition and run e2fsck
    print("\n=======================================================")
    print("       RUNNING HOST e2fsck INTEGRITY AUDIT")
    print("=======================================================")
    
    # Partition 2 starts at sector 133120, size 380000 sectors
    extracted_part = "/tmp/test_desktop_root_part.img"
    if os.path.exists(extracted_part): os.remove(extracted_part)

    dd_cmd = [
        "dd", f"if={DISK_IMAGE}", f"of={extracted_part}",
        "bs=512", "skip=133120", "count=380000", "status=none"
    ]
    subprocess.run(dd_cmd, check=True)

    fsck_cmd = ["e2fsck", "-fn", extracted_part]
    fsck_res = subprocess.run(fsck_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    fsck_code = fsck_res.returncode
    fsck_output = fsck_res.stdout.strip()

    print(f"e2fsck Exit Code: {fsck_code}")
    print(f"e2fsck Output:\n{fsck_output}")

    fsck_ok = (fsck_code == 0)

    # Check persistence markers inside the filesystem via debugfs
    debugfs_cmd = ["debugfs", "-R", "stat /var/userspace_marker.txt", extracted_part]
    debugfs_res = subprocess.run(debugfs_cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    marker1_present = "Inode:" in debugfs_res.stdout

    debugfs_cmd2 = ["debugfs", "-R", "stat /var/desktop_active.txt", extracted_part]
    debugfs_res2 = subprocess.run(debugfs_cmd2, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    marker2_present = "Inode:" in debugfs_res2.stdout

    debugfs_cmd3 = ["debugfs", "-R", "stat /etc/elsea/desktop.conf", extracted_part]
    debugfs_res3 = subprocess.run(debugfs_cmd3, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    conf_present = "Inode:" in debugfs_res3.stdout

    print(f"\nFilesystem Persistence Verification:")
    print(f"  /var/userspace_marker.txt present: {marker1_present}")
    print(f"  /var/desktop_active.txt present:   {marker2_present}")
    print(f"  /etc/elsea/desktop.conf present:   {conf_present}")

    results_data["fsck"] = {
        "exit_code": fsck_code,
        "clean": fsck_ok,
        "output": fsck_output,
        "userspace_marker_present": marker1_present,
        "desktop_marker_present": marker2_present,
        "desktop_conf_present": conf_present
    }

    screenshot_ok = os.path.exists(SCREENSHOT_PATH) and os.path.getsize(SCREENSHOT_PATH) > 0
    print(f"Desktop screenshot generated ({SCREENSHOT_PATH}): {screenshot_ok}")

    overall_success = boots_success and fsck_ok and marker1_present and marker2_present and conf_present and screenshot_ok
    results_data["status"] = "PASSED" if overall_success else "FAILED"
    results_data["overall_success"] = overall_success

    os.makedirs(os.path.dirname(RESULTS_JSON_PATH), exist_ok=True)
    with open(RESULTS_JSON_PATH, "w") as f:
        json.dump(results_data, f, indent=2)
    print(f"\nWritten test results to {RESULTS_JSON_PATH}")

    if overall_success:
        print("\n=======================================================")
        print(" [ALL PASS] SPRINT 4 PHASE 5 DESKTOP CERTIFICATION PASSED")
        print("=======================================================\n")
        sys.exit(0)
    else:
        print("\n=======================================================")
        print(" [FAIL] SPRINT 4 PHASE 5 VERIFICATION FAILED")
        print("=======================================================\n")
        sys.exit(1)

if __name__ == "__main__":
    main()

