#!/usr/bin/env python3
import os
import sys
import time
import socket
import subprocess
import shutil
from PIL import Image

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
LOG_SERIAL = "/tmp/qemu_desktop_s7p2.log"
MON_SOCK = "/tmp/qemu_s7p2_mon.sock"
SCREENSHOT_PATH = "build/sprint7-phase2/uefi_desktop_sprint7_p2.png"
ARTIFACT_SCREENSHOT = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/uefi_desktop_sprint7_p2.png"

def main():
    os.makedirs("build/sprint7-phase2", exist_ok=True)
    if os.path.exists(LOG_SERIAL): os.remove(LOG_SERIAL)
    if os.path.exists(MON_SOCK): os.remove(MON_SOCK)

    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-drive", f"file={UEFI_DISK},format=raw,index=0,media=disk",
        "-netdev", "user,id=net0,net=10.0.2.0/24,dhcpstart=10.0.2.15,dns=10.0.2.3,host=10.0.2.2",
        "-device", "e1000,netdev=net0,mac=52:54:00:12:34:56",
        "-serial", f"file:{LOG_SERIAL}",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none",
        "-m", "2048",
        "-smp", "1"
    ]

    print("[QEMU] Spawning QEMU to capture Sprint 7 Phase 2 Desktop...")
    p = subprocess.Popen(qemu_cmd)

    desktop_started = False
    start_time = time.time()
    while time.time() - start_time < 30:
        if os.path.exists(LOG_SERIAL):
            with open(LOG_SERIAL, "r", errors="ignore") as f:
                content = f.read()
                if "[DESKTOP64] Native Graphical Desktop and Window Manager ACTIVE" in content:
                    print(f"[QEMU] Desktop active after {time.time() - start_time:.1f}s")
                    desktop_started = True
                    time.sleep(2.0)
                    break
        time.sleep(0.5)

    if not desktop_started:
        print("[FAIL] Desktop did not start within 30s")
        p.terminate()
        p.wait()
        sys.exit(1)

    ppm_path = "/tmp/qemu_s7p2_screen.ppm"
    if os.path.exists(ppm_path): os.remove(ppm_path)
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(MON_SOCK)
        time.sleep(0.5)
        sock.recv(1024)
        sock.sendall(f"screendump {ppm_path}\n".encode())
        time.sleep(1.0)
        sock.close()

        if os.path.exists(ppm_path) and os.path.getsize(ppm_path) > 0:
            img = Image.open(ppm_path)
            img.save(SCREENSHOT_PATH)
            shutil.copyfile(SCREENSHOT_PATH, ARTIFACT_SCREENSHOT)
            print(f"[SCREENSHOT] Desktop screenshot saved to {SCREENSHOT_PATH} and {ARTIFACT_SCREENSHOT}")
            os.remove(ppm_path)
        else:
            print("[WARN] Screendump PPM file empty")
    except Exception as e:
        print(f"[WARN] Failed to capture screendump: {e}")

    p.terminate()
    try: p.wait(timeout=2)
    except: p.kill()

if __name__ == "__main__":
    main()
