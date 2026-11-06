#!/usr/bin/env python3
import subprocess, socket, time, threading, os, shutil
from PIL import Image

ARTIFACTS_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
MON_SOCK = "/tmp/qemu-uefi-mon.sock"
SER_SOCK = "/tmp/qemu-uefi-ser.sock"
DISK_IMG = "/home/ubuntu/myos/uefi_disk.img"

def kill_qemu():
    subprocess.run(["killall", "-9", "qemu-system-x86_64"], stderr=subprocess.DEVNULL)
    time.sleep(0.5)

def send_mon(cmd):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(MON_SOCK)
        s.recv(1024)
        s.sendall((cmd + "\n").encode())
        time.sleep(0.1)
        res = s.recv(1024)
        s.close()
        return res
    except Exception as e:
        return None

def boot_uefi_iteration(boot_num, timeout_sec=20, screenshot_path=None):
    kill_qemu()
    if os.path.exists(MON_SOCK): os.remove(MON_SOCK)
    if os.path.exists(SER_SOCK): os.remove(SER_SOCK)

    print(f"\n=======================================================")
    print(f" [UEFI BOOT #{boot_num}] Starting QEMU with {DISK_IMG}")
    print(f"=======================================================\n")

    q = subprocess.Popen([
        "qemu-system-x86_64",
        "-bios", "/usr/share/ovmf/OVMF.fd",
        "-drive", f"file={DISK_IMG},format=raw,index=0,media=disk",
        "-net", "none",
        "-serial", f"unix:{SER_SOCK},server,nowait",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none"
    ])

    time.sleep(1.0)
    ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    ser.connect(SER_SOCK)

    stop_evt = threading.Event()
    tests_completed = threading.Event()
    received_text = []

    def reader():
        buf = ""
        while not stop_evt.is_set():
            try:
                d = ser.recv(1024)
                if d:
                    text = d.decode("latin1", errors="ignore")
                    print(text, end="", flush=True)
                    buf += text
                    if "ALL SPRINT 4 PHASE 3 FILESYSTEM TESTS COMPLETED!" in buf:
                        tests_completed.set()
            except Exception:
                time.sleep(0.02)
        received_text.append(buf)

    t = threading.Thread(target=reader, daemon=True)
    t.start()

    success = tests_completed.wait(timeout=timeout_sec)
    time.sleep(1.0)

    if screenshot_path:
        ppm_path = "/tmp/uefi_screen.ppm"
        send_mon(f"screendump {ppm_path}")
        time.sleep(0.5)
        if os.path.exists(ppm_path):
            img = Image.open(ppm_path)
            img.save(screenshot_path)
            print(f"\n[SCREENSHOT] Saved {img.size[0]}x{img.size[1]} to {screenshot_path}")
            os.remove(ppm_path)

    stop_evt.set()
    kill_qemu()
    ser.close()
    full_log = received_text[0] if received_text else ""
    return success, full_log

def main():
    print("==================================================================")
    print(" ELSEA OS Sprint 4 Phase 3: UEFI 64-Bit Persistence Test Suite    ")
    print("==================================================================")

    # 1. First recreate fresh uefi_disk.img
    if os.path.exists(DISK_IMG): os.remove(DISK_IMG)
    subprocess.run(["make", "uefi_disk.img"], check=True)

    # Boot 1
    s1, l1 = boot_uefi_iteration(1, screenshot_path=f"{ARTIFACTS_DIR}/uefi_fs_boot1.png")
    assert s1, "Boot 1 failed!"
    assert "Persistent boot counter: Boot #1 recorded in /var/boot_count.txt" in l1
    assert "28 PASSED, 0 FAILED" in l1

    # Boot 2
    s2, l2 = boot_uefi_iteration(2)
    assert s2, "Boot 2 failed!"
    assert "Persistent boot counter: Boot #2 recorded in /var/boot_count.txt" in l2
    assert "28 PASSED, 0 FAILED" in l2

    # Boot 3
    s3, l3 = boot_uefi_iteration(3, screenshot_path=f"{ARTIFACTS_DIR}/uefi_fs_desktop.png")
    assert s3, "Boot 3 failed!"
    assert "Persistent boot counter: Boot #3 recorded in /var/boot_count.txt" in l3
    assert "28 PASSED, 0 FAILED" in l3

    print("\n==================================================================")
    print(" [PERSISTENCE AUDIT] Inspecting EXT2 filesystem on host           ")
    print("==================================================================")

    part2_img = "/tmp/uefi_part2.img"
    # Extract partition 2 (start LBA 133120, count 380000)
    subprocess.run([
        "dd", f"if={DISK_IMG}", f"of={part2_img}",
        "bs=512", "skip=133120", "count=380000", "status=none"
    ], check=True)

    # Run e2fsck
    fsck = subprocess.run(["e2fsck", "-fn", part2_img], capture_output=True, text=True)
    print(f"[e2fsck exit code]: {fsck.returncode}")
    print(fsck.stdout)
    assert fsck.returncode == 0, f"e2fsck failed with code {fsck.returncode}!"

    # Verify boot_count
    bc = subprocess.run(["debugfs", "-R", "cat /var/boot_count.txt", part2_img], capture_output=True, text=True)
    print(f"[/var/boot_count.txt]: {bc.stdout.strip()}")
    assert "3" in bc.stdout, f"Expected boot count 3, got {bc.stdout}"

    # Verify /home/user_test.txt
    user_txt = subprocess.run(["debugfs", "-R", "cat /home/user_test.txt", part2_img], capture_output=True, text=True)
    print(f"[/home/user_test.txt]: {user_txt.stdout.strip()}")
    assert "ELSEA OS native 64-bit persistent home profile verified" in user_txt.stdout

    # Verify /etc/test.conf
    test_conf = subprocess.run(["debugfs", "-R", "cat /etc/test.conf", part2_img], capture_output=True, text=True)
    print(f"[/etc/test.conf]: {test_conf.stdout.strip()}")
    assert "persist_mode=verified_active" in test_conf.stdout

    # Verify deleted file does not exist
    del_stat = subprocess.run(["debugfs", "-R", "stat /tmp/temp_token.txt", part2_img], capture_output=True, text=True)
    print(f"[/tmp/temp_token.txt stat]: {del_stat.stderr.strip() or del_stat.stdout.strip()}")
    assert "File not found" in del_stat.stderr or "File not found" in del_stat.stdout

    if os.path.exists(part2_img):
        os.remove(part2_img)

    print("\n==================================================================")
    print(" ALL 3 UEFI COLD BOOTS & HOST FILESYSTEM AUDITS PASSED CLEANLY!  ")
    print("==================================================================")

if __name__ == "__main__":
    main()
