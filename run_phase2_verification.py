import subprocess
import socket
import time
import os

print("Rebuilding elsea.iso...")
res = subprocess.run(["make", "elsea.iso"], capture_output=True, text=True)
if res.returncode != 0:
    print("Build failed:\n", res.stderr)
    exit(1)
print("Build succeeded cleanly!")

# Remove old storage_test.log
if os.path.exists("storage_test.log"):
    os.remove("storage_test.log")

# Kill any existing QEMU
subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

print("Starting QEMU for Phase 2 Storage & State Machine verification...")
qemu = subprocess.Popen([
    "qemu-system-i386", "-m", "2048M", "-cdrom", "elsea.iso",
    "-drive", "file=disk.img,format=raw,index=0,media=disk",
    "-drive", "file=ext2_disk.img,format=raw,if=none,id=ahcidisk", "-device", "ahci,id=ahci", "-device", "ide-hd,drive=ahcidisk,bus=ahci.0",
    "-drive", "file=nvme_disk.img,format=raw,if=none,id=nvmedisk", "-device", "nvme,serial=deadbeef,drive=nvmedisk",
    "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0",
    "-audiodev", "pa,id=snd0", "-device", "sb16,audiodev=snd0",
    "-usb", "-device", "usb-tablet",
    "-display", "none",
    "-serial", "file:storage_test.log",
    "-monitor", "unix:/tmp/qemu-monitor.sock,server,nowait"
])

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

print("Waiting for bootloader...")
time.sleep(2)
send_monitor_cmd("sendkey ret")

print("Waiting for kernel initialization & storage tests (12s)...")
time.sleep(12)

qemu.terminate()
time.sleep(1)

if os.path.exists("storage_test.log"):
    print("\n================== SERIAL LOG OUTPUT ==================")
    with open("storage_test.log", "r", errors="ignore") as f:
        content = f.read()
        print(content)
else:
    print("storage_test.log not generated!")

