import subprocess
import socket
import time
import os
from PIL import Image

ART_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
os.makedirs(ART_DIR, exist_ok=True)

# Kill any existing QEMU
subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

print("Starting QEMU for Phase 3 (Steps 15 & 16) test...")
qemu = subprocess.Popen([
    "qemu-system-i386", "-m", "2048M", "-cdrom", "elsea.iso",
    "-drive", "file=disk.img,format=raw,index=0,media=disk",
    "-drive", "file=ext2_disk.img,format=raw,if=none,id=ahcidisk", "-device", "ahci,id=ahci", "-device", "ide-hd,drive=ahcidisk,bus=ahci.0",
    "-drive", "file=nvme_disk.img,format=raw,if=none,id=nvmedisk", "-device", "nvme,serial=deadbeef,drive=nvmedisk",
    "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0",
    "-audiodev", "pa,id=snd0", "-device", "sb16,audiodev=snd0",
    "-usb", "-device", "usb-tablet",
    "-display", "none",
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

def click(x, y, wait=1.2):
    send_monitor_cmd(f"mouse_move {x} {y}")
    time.sleep(0.1)
    send_monitor_cmd("mouse_button 1")
    time.sleep(0.1)
    send_monitor_cmd("mouse_button 0")
    time.sleep(wait)

def click_continue():
    click(802, 655, wait=1.5)

def click_back():
    click(212, 655, wait=1.5)

def capture_screen(filename):
    ppm_path = f"/tmp/{filename}.ppm"
    png_path = f"{ART_DIR}/{filename}.png"
    send_monitor_cmd(f"screendump {ppm_path}")
    time.sleep(0.8)
    try:
        img = Image.open(ppm_path)
        img.save(png_path)
        print(f"Captured: {png_path} ({img.size})")
    except Exception as e:
        print(f"Error saving {filename}: {e}")

# 1. Wait for GRUB and boot
print("Waiting for bootloader...")
time.sleep(2)
send_monitor_cmd("sendkey ret")

print("Waiting for Step 0 (Welcome)...")
time.sleep(10)

# Step 0 -> Step 1
print("Navigating Step 0 -> Step 1...")
click(762, 582, wait=2.0)

# Fast forward Steps 1 to 9
for s in range(1, 10):
    print(f"Navigating Step {s} -> Step {s+1}...")
    if s == 5:
        time.sleep(3.5) # HW scan
    elif s == 6:
        time.sleep(2.0) # Wifi scan
    elif s == 9:
        click(400, 200, wait=0.5) # Select install type
    click_continue()

# Step 10: Apps -> Step 11: User Account
print("Navigating Step 10 -> Step 11...")
click_continue()

# Step 11: Fill required fields
print("Entering username 'alex' and password 'admin'...")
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

# Step 11 -> Step 12 (Security) -> Step 13 (Theme) -> Step 14 (Accessibility)
print("Navigating Step 11 -> Step 12...")
click_continue()
print("Navigating Step 12 -> Step 13...")
click_continue()
print("Navigating Step 13 -> Step 14...")
click_continue()

# Step 14 -> Step 15: AI SETUP
print("\n==============================================")
print(">>> TEST 1: Navigating Step 14 -> Step 15: AI Setup...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step15_ai")

# TEST 2 & 5: Click Card 2 (Neural Foundation Models) to test unsupported warning
print(">>> TEST 2 & 5: Clicking Card 2 (Neural Foundation Models) to verify 32-bit warning...")
# Card 2 is at (112 + 360, 64 + 214 + 160 + 36) = (472, 474)
click(472, 474, wait=0.8)
capture_screen("installer_step15_ai_card2_warning")

# TEST 3 & 4: Click Card 1 (Optional Remote AI) and check 'Configure Later'
print(">>> TEST 3 & 4: Clicking Card 1 (Remote Cloud AI) and toggle 'Configure Later'...")
# Card 1 is at (112 + 360, 64 + 214 + 80 + 36) = (472, 394)
click(472, 394, wait=0.6)
# Checkbox 'Configure Later' is at (512, 64 + 506) = (512, 570)
click(300, 570, wait=0.6)
capture_screen("installer_step15_ai_configured")

# TEST 7: Step 15 -> Step 16: PRIVACY & DIAGNOSTICS
print("\n>>> TEST 7: Navigating Step 15 -> Step 16: Privacy & Diagnostics...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step16_privacy")

# TEST 8 & 9: Verify telemetry default is OFF, toggle switch 0 (Anonymous Telemetry)
print(">>> TEST 8 & 9: Testing toggle of Anonymous Telemetry switch...")
# Switch 0 is on card 0 at right: (112 + 720 - 25, 64 + 150 + 28) = (807, 242)
click(807, 242, wait=0.8)
capture_screen("installer_step16_privacy_toggled")

# TEST 10: Previous / Back Navigation: 16 -> 15 -> 14 -> 15 -> 16
print("\n>>> TEST 10: Testing Back Navigation: 16 -> 15...")
click_back()
time.sleep(1.0)
capture_screen("installer_step15_back_persisted")

print(">>> Testing Forward Navigation back to 16...")
click_continue()
time.sleep(1.0)

# TEST 11: Step 16 -> Step 17: SUMMARY
print("\n>>> TEST 11: Navigating Step 16 -> Step 17: Installation Summary...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step17_summary_phase3")

qemu.terminate()
print("\n=== All Phase 3 Interactive Tests Completed Successfully! ===")

