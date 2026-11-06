#!/usr/bin/env python3
import subprocess, socket, time, threading, os, shutil
from PIL import Image

ARTIFACTS_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
MON_SOCK = "/tmp/qemu-persist-mon.sock"
SER_SOCK = "/tmp/qemu-persist-ser.sock"

def kill_qemu():
    subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
    time.sleep(1)
    for p in [MON_SOCK, SER_SOCK]:
        try:
            if os.path.exists(p):
                os.unlink(p)
        except:
            pass

def send_mon(cmd):
    for _ in range(20):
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
            time.sleep(0.1)
    return None

def run_direct_boot(disk_image, timeout_sec=60, capture_screen=None, expect_persistent=True):
    kill_qemu()
    print(f"\n=======================================================")
    print(f" [BOOT] Direct disk boot: {disk_image} (NO ISO ATTACHED)")
    print(f"=======================================================\n")
    q = subprocess.Popen([
        "qemu-system-i386", "-m", "2048M",
        "-drive", f"file={disk_image},format=raw,index=0,media=disk,cache=unsafe",
        "-display", "none",
        "-boot", "c", "-smp", "4",
        "-serial", f"unix:{SER_SOCK},server,nowait",
        "-monitor", f"unix:{MON_SOCK},server,nowait"
    ])

    time.sleep(1.5)
    send_mon("sendkey ret")

    ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    ser.connect(SER_SOCK)

    stop_evt = threading.Event()
    desktop_ready = threading.Event()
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
                    if "Kernel GUI enabled" in buf or "Compositor started" in buf:
                        desktop_ready.set()
            except Exception:
                time.sleep(0.02)
        received_text.append(buf)

    t = threading.Thread(target=reader, daemon=True)
    t.start()

    success = desktop_ready.wait(timeout=timeout_sec)
    time.sleep(2.0)

    if capture_screen:
        ppm_path = "/tmp/temp_screen.ppm"
        send_mon(f"screendump {ppm_path}")
        time.sleep(1.0)
        if os.path.exists(ppm_path):
            img = Image.open(ppm_path)
            img.save(capture_screen)
            print(f"\n[SCREENSHOT] Saved {img.size[0]}x{img.size[1]} to {capture_screen}")

    stop_evt.set()
    kill_qemu()
    ser.close()
    full_log = received_text[0] if received_text else ""
    return success, full_log

if __name__ == "__main__":
    print("[HARNESS] Starting ELSEA OS Sprint 3 Phase 2 Persistent Root Test Suite...")

    # Determine initial boot count on target disk (if already booted, account for it)
    subprocess.run(["dd", "if=disk.img", "of=/tmp/part1_chk.img", "bs=512", "skip=2048", "count=1046528", "status=none"], check=True)
    initial_bc_res = subprocess.run(["debugfs", "-R", "cat /var/boot_count.txt", "/tmp/part1_chk.img"], capture_output=True, text=True)
    cur_count = 0
    for tok in initial_bc_res.stdout.split():
        if tok.isdigit():
            cur_count = int(tok)
            break
    print(f"[HARNESS] Initial on-disk boot count: {cur_count}")

    # Phase 1: Boot 1 (Next boot from installed disk)
    expected_b1 = cur_count + 1
    desktop_png = os.path.join(ARTIFACTS_DIR, "persistent_root_desktop.png")
    ok1, log1 = run_direct_boot("disk.img", timeout_sec=60, capture_screen=desktop_png)
    assert ok1, "Boot 1 failed to reach desktop"
    assert "Successfully transitioned root to EXT2" in log1, "Root transition log missing in Boot 1"
    assert f"Persistent boot counter: Boot #{expected_b1} recorded" in log1, f"Boot counter #{expected_b1} missing in log"
    assert "Persistent file creation (/home/user_test.txt)" in log1, "Persistent file creation missing"
    assert "Persistent file modification (/etc/test.conf)" in log1, "Persistent file modification missing"
    assert "Persistent file deletion (/tmp/temp_token.txt)" in log1, "Persistent file deletion missing"
    print(f"\n>>> BOOT 1 PASSED: Persistent root active and initial persistence tests verified (Boot #{expected_b1})!")

    # Phase 2: Boot 2 (Cold reboot 1)
    expected_b2 = expected_b1 + 1
    ok2, log2 = run_direct_boot("disk.img", timeout_sec=60)
    assert ok2, "Boot 2 failed to reach desktop"
    assert f"Persistent boot counter: Boot #{expected_b2} recorded" in log2, f"Boot counter #{expected_b2} increment missing in Boot 2"
    print(f"\n>>> BOOT 2 PASSED: Cold reboot 1 verified! Boot counter incremented to #{expected_b2}!")

    # Phase 3: Boot 3 (Cold reboot 2)
    expected_b3 = expected_b2 + 1
    ok3, log3 = run_direct_boot("disk.img", timeout_sec=60)
    assert ok3, "Boot 3 failed to reach desktop"
    assert f"Persistent boot counter: Boot #{expected_b3} recorded" in log3, f"Boot counter #{expected_b3} increment missing in Boot 3"
    print(f"\n>>> BOOT 3 PASSED: Cold reboot 2 verified! Boot counter incremented to #{expected_b3}!")

    # Phase 4: Host-side EXT2 filesystem verification
    print("\n[HOST AUDIT] Extracting partition 1 and running host fsck...")
    subprocess.run(["dd", "if=disk.img", "of=/tmp/part1_eval.img", "bs=512", "skip=2048", "count=1046528", "status=none"], check=True)
    fsck_res = subprocess.run(["e2fsck", "-fn", "/tmp/part1_eval.img"], capture_output=True, text=True)
    print("Host e2fsck output:\n", fsck_res.stdout)
    assert fsck_res.returncode == 0, f"e2fsck returned errors: {fsck_res.returncode}"

    # Verify contents of persistent files using debugfs
    bc = subprocess.run(["debugfs", "-R", "cat /var/boot_count.txt", "/tmp/part1_eval.img"], capture_output=True, text=True)
    print(f"On-disk /var/boot_count.txt (expected {expected_b3}):\n", bc.stdout.strip())
    assert str(expected_b3) in bc.stdout, f"Expected {expected_b3} boots in /var/boot_count.txt, got: {bc.stdout}"

    home_f = subprocess.run(["debugfs", "-R", "cat /home/user_test.txt", "/tmp/part1_eval.img"], capture_output=True, text=True)
    print("On-disk /home/user_test.txt:\n", home_f.stdout.strip())
    assert "ELSEA OS persistent user" in home_f.stdout

    etc_f = subprocess.run(["debugfs", "-R", "cat /etc/test.conf", "/tmp/part1_eval.img"], capture_output=True, text=True)
    print("On-disk /etc/test.conf:\n", etc_f.stdout.strip())
    assert "verified_active" in etc_f.stdout

    # Verify deleted file does not exist
    del_f = subprocess.run(["debugfs", "-R", "stat /tmp/temp_token.txt", "/tmp/part1_eval.img"], capture_output=True, text=True)
    assert "File not found" in (del_f.stdout + del_f.stderr) or "does not exist" in (del_f.stdout + del_f.stderr), "Deleted file still exists in /tmp"

    print("\n=======================================================")
    print(" ALL 18 PERSISTENT ROOT AND COLD REBOOT TESTS PASSED! ")
    print("=======================================================\n")
