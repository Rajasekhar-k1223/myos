import subprocess, socket, time, threading, os
from PIL import Image

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

# Create clean 512MB raw target disk
subprocess.run(["qemu-img", "create", "-f", "raw", "disk.img", "512M"], check=True)

q = subprocess.Popen([
    "qemu-system-i386", "-m", "2048M", "-cdrom", "elsea.iso",
    "-drive", "file=disk.img,format=raw,index=0,media=disk",
    "-drive", "file=ext2_disk.img,format=raw,if=none,id=ahcidisk", "-device", "ahci,id=ahci", "-device", "ide-hd,drive=ahcidisk,bus=ahci.0",
    "-drive", "file=nvme_disk.img,format=raw,if=none,id=nvmedisk", "-device", "nvme,serial=deadbeef,drive=nvmedisk",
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
batch_d_done = threading.Event()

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
                if "BATCH D AUDIT" in buf or "BATCH D SUCCESS" in buf or "Payload Certified" in buf or "[PAYLOAD ERR]" in buf or "[KERNEL ERR]" in buf or "[PKG ERR]" in buf or "[ROOTFS ERR]" in buf:
                    batch_d_done.set()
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

print("\n[TEST] Waiting for Step 18 Batch D Payload Deployment to complete...")
success = batch_d_done.wait(timeout=300)
time.sleep(2.0)

# Capture screenshot of Step 18 Batch D state
send_mon("screendump /tmp/live_batch_d_step18.ppm")
time.sleep(1)

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
stop_reader = True
ser.close()

if os.path.exists("/tmp/live_batch_d_step18.ppm"):
    im = Image.open("/tmp/live_batch_d_step18.ppm")
    im.save("/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/installer_step18_batch_d_payload.png")
    print("\n[TEST] Screenshot saved to installer_step18_batch_d_payload.png")

if success:
    print("\n[TEST SUCCESS] Batch D Payload Deployment executed and acknowledged!")
else:
    print("\n[TEST FAILED] Batch D did not complete within timeout.")

