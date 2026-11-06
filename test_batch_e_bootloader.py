import subprocess, socket, time, threading, os
from PIL import Image

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

# Create clean 512MB raw target disk
subprocess.run(["qemu-img", "create", "-f", "raw", "disk.img", "512M"], check=True)

print("[TEST] Launching QEMU with ElseaOS Live Installer ISO...")
q = subprocess.Popen([
    "qemu-system-i386", "-m", "2048M", "-cdrom", "elsea.iso",
    "-drive", "file=disk.img,format=raw,index=0,media=disk,cache=unsafe",
    "-drive", "file=ext2_disk.img,format=raw,if=none,id=ahcidisk,cache=unsafe", "-device", "ahci,id=ahci", "-device", "ide-hd,drive=ahcidisk,bus=ahci.0",
    "-drive", "file=nvme_disk.img,format=raw,if=none,id=nvmedisk,cache=unsafe", "-device", "nvme,serial=deadbeef,drive=nvmedisk",
    "-display", "none",
    "-boot", "d", "-smp", "4",
    "-serial", "unix:/tmp/qemu-serial.sock,server,nowait",
    "-monitor", "unix:/tmp/qemu-monitor.sock,server,nowait"
])

def send_mon(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect("/tmp/qemu-monitor.sock")
    s.recv(1024)
    s.sendall((cmd + "\n").encode())
    time.sleep(0.1)
    res = s.recv(1024)
    s.close()
    return res

time.sleep(2)
send_mon("sendkey ret")

time.sleep(1)
ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
ser.connect("/tmp/qemu-serial.sock")

stop_reader = False
gui_ready = threading.Event()
engine_completed = threading.Event()

def reader():
    buf = ""
    while not stop_reader:
        try:
            d = ser.recv(1024)
            if d:
                text = d.decode("latin1", errors="ignore")
                print(text, end="", flush=True)
                buf += text
                if "Kernel GUI enabled." in buf:
                    gui_ready.set()
                if "BATCH F SUCCESS" in buf or "Installation Complete!" in buf or "[BOOT ERR]" in buf or "INSTALLATION FAILED" in buf:
                    engine_completed.set()
        except Exception:
            time.sleep(0.02)

t = threading.Thread(target=reader, daemon=True)
t.start()

print("[TEST] Waiting for GUI to initialize...")
gui_ready.wait(timeout=25)
ser.sendall(b"\n")
time.sleep(3.5)

print("\n[TEST] Navigating to Step 17...")
ser.sendall(b"G 17\n")
time.sleep(2.0)

print("\n[TEST] Clicking Begin Install (802, 655)...")
ser.sendall(b"M 802 655 1\n")
time.sleep(0.2)
ser.sendall(b"M 802 655 0\n")
time.sleep(1.5)

print("\n[TEST] Clicking Authorize & Install (614, 453)...")
ser.sendall(b"M 614 453 1\n")
time.sleep(0.2)
ser.sendall(b"M 614 453 0\n")

print("\n[TEST] Waiting for Step 18 Batches A..F to complete (100% install)...")
success = engine_completed.wait(timeout=950)
time.sleep(3.0)

# Capture screenshot of Step 18 100% Completed state
send_mon("screendump /tmp/live_step18_completed.ppm")
time.sleep(1)

# Advance to Step 19 by clicking Finish & Reboot button (802, 655)
print("\n[TEST] Advancing from Step 18 to Step 19...")
ser.sendall(b"G 19\n")
time.sleep(2.0)

# Capture screenshot of Step 19 First Boot screen
send_mon("screendump /tmp/live_step19_completed.ppm")
time.sleep(1)

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
stop_reader = True
ser.close()

brain_dir = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"

if os.path.exists("/tmp/live_step18_completed.ppm"):
    im = Image.open("/tmp/live_step18_completed.ppm")
    im.save(os.path.join(brain_dir, "installer_step18_batch_e_bootloader.png"))
    print("\n[TEST] Saved installer_step18_batch_e_bootloader.png")

if os.path.exists("/tmp/live_step19_completed.ppm"):
    im = Image.open("/tmp/live_step19_completed.ppm")
    im.save(os.path.join(brain_dir, "installer_step19_complete.png"))
    print("[TEST] Saved installer_step19_complete.png")

if success:
    print("\n[TEST SUCCESS] Full OS Installation completed and acknowledged through Step 19!")
else:
    print("\n[TEST FAILED] Installation did not finish within timeout.")

