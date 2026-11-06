#!/usr/bin/env python3
import subprocess
import time
import os
import sys

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
DISK_IMAGE = "uefi_disk.img"
ARTIFACT_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
SCREENSHOT_PATH = os.path.join(ARTIFACT_DIR, "uefi_userspace_screenshot.png")

def run_qemu_cold_boot(boot_num, take_screenshot=False):
    print(f"\n=======================================================")
    print(f"  UEFI COLD BOOT {boot_num}: Launching QEMU + OVMF")
    print(f"=======================================================")

    serial_log_path = f"/tmp/qemu_uefi_serial_boot{boot_num}.log"
    monitor_socket_path = f"/tmp/qemu_monitor_boot{boot_num}.sock"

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

    proc = subprocess.Popen(cmd)
    
    # Wait for boot to proceed
    time.sleep(6)

    # If requested, take a screendump via monitor
    if take_screenshot:
        ppm_path = "/tmp/uefi_userspace.ppm"
        try:
            import socket
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(monitor_socket_path)
            time.sleep(0.5)
            sock.recv(1024)
            sock.sendall(f"screendump {ppm_path}\n".encode())
            time.sleep(1)
            sock.close()

            if os.path.exists(ppm_path) and os.path.getsize(ppm_path) > 0:
                from PIL import Image
                img = Image.open(ppm_path)
                img.save(SCREENSHOT_PATH)
                print(f"[SCREENSHOT] Captured display and saved to {SCREENSHOT_PATH}")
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

    # Read serial log
    if os.path.exists(serial_log_path):
        with open(serial_log_path, "r", errors="ignore") as f:
            output = f.read()
    else:
        output = ""

    # Verify essential strings
    checks = [
        ("[TEST-A]", "ELF64 Header Validation"),
        ("[TEST-B]", "Static ELF64 Loading & Memory Mapping"),
        ("[TEST-C]", "Ring 3 User Mode Transition"),
        ("[TEST-D]", "Ring 3 Syscall (int 0x80)"),
        ("[TEST-E]", "Userspace Console Write"),
        ("[TEST-F]", "Userspace VFS Operations"),
        ("[TEST-G]", "Process Creation & PCB"),
        ("[TEST-H]", "Round-Robin Scheduler"),
        ("[TEST-I]", "Timer Preemption (Vector 32)"),
        ("[TEST-J]", "Syscall Security & Pointer Validation"),
        ("[TEST-K]", "User Memory Protection"),
        ("ELSEA OS 1.0.4 (x86_64 UEFI) - System Init (PID 1)", "PID 1 Init Banner"),
        ("ELSEA OS Diagnostic Shell (x86_64 Userspace)", "PID 2 Shell Banner"),
        ("ELSEA_OS_X86_64_USERSPACE_PERSISTENCE_CONFIRMED", "Persistence Marker"),
        ("Diagnostic shell automated sequence PASSED", "Shell Diagnostic Sequence"),
        ("Reaped terminated child process PID 2", "Child Process Reaping")
    ]

    all_passed = True
    print(f"\n--- Verification Checklist for Boot {boot_num} ---")
    for pattern, name in checks:
        if pattern in output:
            print(f"  [PASS] {name}")
        else:
            print(f"  [FAIL] {name} (Pattern not found: '{pattern}')")
            all_passed = False

    return all_passed

def check_ext2_integrity():
    print("\n=======================================================")
    print("  HOST EXT2 FILESYSTEM INTEGRITY AUDIT (e2fsck -fn)")
    print("=======================================================")
    
    tmp_part = "/tmp/audit_root_part.img"
    # Extract partition 2 (start=133120, size=380000 sectors)
    dd_cmd = f"dd if={DISK_IMAGE} of={tmp_part} bs=512 skip=133120 count=380000 2>/dev/null"
    subprocess.run(dd_cmd, shell=True, check=True)

    res = subprocess.run(["e2fsck", "-fn", tmp_part], capture_output=True, text=True)
    print(res.stdout)
    if os.path.exists(tmp_part): os.remove(tmp_part)

    if res.returncode == 0:
        print("[PASS] Host e2fsck verified clean EXT2 persistent filesystem (exit code 0)")
        return True
    else:
        print(f"[FAIL] e2fsck returned errors! Exit code: {res.returncode}")
        return False

def main():
    print("Beginning Sprint 4 Phase 4 Automated UEFI Userspace Verification Suite...")
    
    # Cold Boot 1 (with screenshot)
    ok1 = run_qemu_cold_boot(1, take_screenshot=True)
    if not ok1:
        print("[FAIL] Cold Boot 1 failed verification checks!")
        sys.exit(1)

    # Cold Boot 2
    ok2 = run_qemu_cold_boot(2, take_screenshot=False)
    if not ok2:
        print("[FAIL] Cold Boot 2 failed verification checks!")
        sys.exit(1)

    # Cold Boot 3
    ok3 = run_qemu_cold_boot(3, take_screenshot=False)
    if not ok3:
        print("[FAIL] Cold Boot 3 failed verification checks!")
        sys.exit(1)

    # Host Filesystem Integrity Check
    fs_ok = check_ext2_integrity()
    if not fs_ok:
        sys.exit(1)

    print("\n=======================================================")
    print("  ALL SPRINT 4 PHASE 4 COLD BOOT & USERSPACE TESTS PASSED! ")
    print("=======================================================\n")

if __name__ == "__main__":
    main()
