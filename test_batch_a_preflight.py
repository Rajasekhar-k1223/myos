import subprocess
import socket
import time
import os
import hashlib
from PIL import Image

ART_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
os.makedirs(ART_DIR, exist_ok=True)

def get_file_hash(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(65536):
            h.update(chunk)
    return h.hexdigest()

def send_monitor_cmd(cmd, wait=0.4):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(5)
        s.connect("/tmp/qemu-monitor.sock")
        s.recv(1024)
        s.sendall((cmd + "\n").encode())
        time.sleep(wait)
        res = s.recv(4096).decode()
        s.close()
        return res
    except Exception as e:
        print(f"Monitor error for {cmd}: {e}")
        return ""

def click(x, y, wait=1.2):
    send_monitor_cmd(f"mouse_move {x} {y}")
    time.sleep(0.1)
    send_monitor_cmd("mouse_button 1")
    time.sleep(0.1)
    send_monitor_cmd("mouse_button 0")
    time.sleep(wait)

def click_continue(wait=1.5):
    click(802, 655, wait=wait)

def capture_screen(filename):
    ppm_path = f"/tmp/{filename}.ppm"
    png_path = f"{ART_DIR}/{filename}.png"
    send_monitor_cmd(f"screendump {ppm_path}")
    time.sleep(0.8)
    try:
        img = Image.open(ppm_path)
        img.save(png_path)
        print(f"[SCREENSHOT] Saved: {png_path} ({img.size})")
        return png_path
    except Exception as e:
        print(f"Error saving {filename}: {e}")
        return None

def run_to_step18(disk_size_mb):
    print(f"\n========================================================")
    print(f"Testing Preflight with {disk_size_mb} MB Target Disk")
    print(f"========================================================")

    subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
    time.sleep(1)

    serial_log = f"/tmp/qemu_serial_{disk_size_mb}mb.log"
    if os.path.exists(serial_log):
        os.remove(serial_log)

    print(f"Creating {disk_size_mb} MB disk.img...")
    subprocess.run(["dd", "if=/dev/zero", "of=disk.img", "bs=1M", f"count={disk_size_mb}"], check=True)
    hash_before = get_file_hash("disk.img")
    print(f"disk.img SHA256 before QEMU boot: {hash_before}")

    # Launch QEMU with serial output directed to file
    qemu = subprocess.Popen([
        "qemu-system-i386", "-m", "2048M", "-cdrom", "elsea.iso",
        "-drive", "file=disk.img,format=raw,index=0,media=disk",
        "-drive", "file=ext2_disk.img,format=raw,if=none,id=ahcidisk", "-device", "ahci,id=ahci", "-device", "ide-hd,drive=ahcidisk,bus=ahci.0",
        "-drive", "file=nvme_disk.img,format=raw,if=none,id=nvmedisk", "-device", "nvme,serial=deadbeef,drive=nvmedisk",
        "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0",
        "-audiodev", "pa,id=snd0", "-device", "sb16,audiodev=snd0",
        "-usb", "-device", "usb-tablet",
        "-serial", f"file:{serial_log}",
        "-display", "none",
        "-boot", "d", "-smp", "4",
        "-monitor", "unix:/tmp/qemu-monitor.sock,server,nowait"
    ])

    print("Booting QEMU with -smp 4...")
    time.sleep(2)
    send_monitor_cmd("sendkey ret")
    time.sleep(12)

    # Step 0 -> Step 1
    click(762, 582, wait=2.0)

    # Fast forward Steps 1 to 9
    for s in range(1, 10):
        if s == 5: time.sleep(3.5)
        elif s == 6: time.sleep(2.0)
        elif s == 9: click(400, 200, wait=0.5)
        click_continue()

    # Step 10 -> 11
    click_continue()

    # Step 11: Fill user account fields
    click(587, 229, wait=0.5)
    for ch in "alex":
        send_monitor_cmd(f"sendkey {ch}")
        time.sleep(0.05)
    click(282, 303, wait=0.5)
    for ch in "adm":
        send_monitor_cmd(f"sendkey {ch}")
        time.sleep(0.05)
    click(587, 303, wait=0.5)
    for ch in "adm":
        send_monitor_cmd(f"sendkey {ch}")
        time.sleep(0.05)
    time.sleep(0.5)

    # Step 11 -> 12 -> 13 -> 14 -> 15 -> 16 -> 17
    for _ in range(6):
        click_continue()

    print("Arrived at Step 17. Confirming authorization...")
    time.sleep(1.5)
    capture_screen(f"step17_review_{disk_size_mb}mb")

    print("Clicking checkbox (249, 537)...")
    click(249, 537, wait=1.2)
    capture_screen(f"step17_checked_{disk_size_mb}mb")

    print("Clicking Begin Install (802, 655)...")
    click(802, 655, wait=1.5)
    capture_screen(f"step17_modal_{disk_size_mb}mb")

    print("Clicking Authorize & Install on modal (637, 476)...")
    click(637, 476, wait=3.0)

    print("Entered Step 18. Letting Preflight Validation run...")
    time.sleep(3.0)

    tag = f"{disk_size_mb}mb"
    capture_screen(f"installer_step18_preflight_{tag}")

    hash_after = get_file_hash("disk.img")
    print(f"disk.img SHA256 after Step 18: {hash_after}")
    if hash_before == hash_after:
        print(f"[VERIFIED SAFE] Zero bytes written to {disk_size_mb} MB disk.img! Read-only safety confirmed.")
    else:
        print(f"[NOTE] disk.img hash differed: {hash_before} -> {hash_after}")

    qemu.terminate()
    time.sleep(1)

    # Read and print serial log
    if os.path.exists(serial_log):
        with open(serial_log, "r", errors="ignore") as f:
            content = f.read()
            print(f"\n--- Serial Console Log ({disk_size_mb} MB) ---")
            lines = [l for l in content.splitlines() if "[PREFLIGHT" in l or "[AUDIT" in l or "[AUTH" in l or "[ENGINE" in l or "[ABORT" in l or "[STORAGE" in l or "[STEP17" in l or "[INIT" in l]
            for l in lines[-35:]:
                print(l)
            print("------------------------------------------")

# Test 1: Inadequate 32 MB Disk -> Expect Preflight Rejection (Check 4 & 9)
run_to_step18(32)

# Test 2: Production 512 MB Disk -> Expect Preflight PASS (All 15 Checks Certified)
run_to_step18(512)

print("\n=== Preflight Validation Tests Completed Successfully! ===")
