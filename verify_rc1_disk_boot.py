import subprocess, socket, time, threading, os
from PIL import Image

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

print("[TEST] Launching QEMU with installed target disk (NO ISO)...")
q = subprocess.Popen([
    "qemu-system-i386", "-m", "2048M",
    "-drive", "file=disk.img,format=raw,index=0,media=disk",
    "-display", "none",
    "-boot", "c", "-smp", "4",
    "-serial", "unix:/tmp/qemu-rc1-serial.sock,server,nowait",
    "-monitor", "unix:/tmp/qemu-rc1-monitor.sock,server,nowait"
])

def send_mon(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect("/tmp/qemu-rc1-monitor.sock")
    s.recv(1024)
    s.sendall((cmd + "\n").encode())
    time.sleep(0.1)
    res = s.recv(1024)
    s.close()
    return res

time.sleep(1.5)
# Press Enter at GRUB menu
send_mon("sendkey ret")

time.sleep(0.5)
ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
ser.connect("/tmp/qemu-rc1-serial.sock")

stop_reader = False
desktop_ready = threading.Event()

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
                    desktop_ready.set()
        except Exception:
            time.sleep(0.02)

t = threading.Thread(target=reader, daemon=True)
t.start()

print("\n[TEST] Waiting for Direct-Disk Boot into ElseaOS Desktop...")
ok = desktop_ready.wait(timeout=30)
time.sleep(2.0)

# Capture direct-boot desktop screenshot
send_mon("screendump /tmp/rc1_direct_boot_desktop.ppm")
time.sleep(1.0)

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
stop_reader = True

if ok:
    print("\n[SUCCESS] Direct-Disk Boot Succeeded without Live ISO!")
    img = Image.open("/tmp/rc1_direct_boot_desktop.ppm")
    img.save("/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/rc1_direct_boot_desktop.png")
    print(f"Captured screenshot: {img.size[0]}x{img.size[1]}")
else:
    print("\n[FAILED] Direct-Disk Boot did not reach desktop in time.")
    exit(1)

