import subprocess
import socket
import time
import os
import hashlib
from PIL import Image

ART_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
os.makedirs(ART_DIR, exist_ok=True)

# Kill any existing QEMU
subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

# Compute hash of disk.img before running to verify read-only safety of Step 17
def get_file_hash(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(65536):
            h.update(chunk)
    return h.hexdigest()

disk_hash_before = get_file_hash("disk.img")
print(f"Pre-test disk.img SHA256: {disk_hash_before}")

print("Starting QEMU for Sprint 2 Phase 4 (Step 17: Installation Summary & Authorization)...")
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

def click_continue(wait=1.5):
    click(802, 655, wait=wait)

def click_back(wait=1.5):
    click(212, 655, wait=wait)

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

# 1. Boot sequence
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
        time.sleep(2.0) # Network scan
    elif s == 9:
        click(400, 200, wait=0.5) # Select install type
    click_continue()

# Step 10: Software Selection -> Step 11: User Account
print("Navigating Step 10 -> Step 11...")
click_continue()

# Step 11: Fill user account fields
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

# Step 11 -> Step 12 (Security) -> Step 13 (Theme) -> Step 14 (Accessibility) -> Step 15 (AI) -> Step 16 (Privacy)
print("Navigating Step 11 -> Step 12 (Security)...")
click_continue()
print("Navigating Step 12 -> Step 13 (Theme)...")
click_continue()
print("Navigating Step 13 -> Step 14 (Accessibility)...")
click_continue()
print("Navigating Step 14 -> Step 15 (AI Setup)...")
click_continue()
print("Navigating Step 15 -> Step 16 (Privacy & Diagnostics)...")
click_continue()

# Step 16 -> Step 17: SUMMARY SCREEN
print("\n" + "="*60)
print(">>> ENTERING STEP 17: Installation Summary & Final Authorization")
print("="*60)
click_continue(wait=2.0)

# Capture initial review screen
capture_screen("installer_step17_review")

# TEST 1: Click "Begin Install" without checking the confirmation box
print("\n>>> TEST 1: Clicking 'Begin Install' while checkbox is unchecked...")
click(802, 655, wait=1.0)
capture_screen("installer_step17_unconfirmed_click")

# TEST 2: Click Confirmation Checkbox
print("\n>>> TEST 2: Clicking confirmation checkbox...")
# Checkbox icon is around (240, 588)
click(240, 588, wait=1.0)
capture_screen("installer_step17_checked")

# TEST 3: Click "Begin Install" now that checkbox is checked -> Expect Confirmation Modal Dialog
print("\n>>> TEST 3: Clicking 'Begin Install' to trigger 2nd-level confirmation modal...")
click(802, 655, wait=1.5)
capture_screen("installer_step17_modal")

# TEST 4: Click "Back to Review" on Modal -> Expect Modal to Dismiss
print("\n>>> TEST 4: Clicking 'Back to Review' to cancel authorization modal...")
# Cancel button on modal is around (372, 466)
click(372, 466, wait=1.2)
capture_screen("installer_step17_modal_dismissed")

# TEST 5: Test Edit button: Jump to Step 7 (Storage)
print("\n>>> TEST 5: Clicking 'Edit Disk' button on Card 1 to jump to Step 7...")
# 'Edit Disk' button on Card 1 is at top right of card 1: x ~ 780, y ~ 185
click(780, 185, wait=2.0)
capture_screen("installer_step17_jump_to_step7")

# Verify disk selection is present in Step 7, click disk item 0 to re-select
print(">>> Re-selecting disk in Step 7 to trigger authorization invalidation...")
click(400, 220, wait=1.0) # Select disk item
capture_screen("installer_step7_reselected")

# Navigate forward from Step 7 back to Step 17
print(">>> Navigating forward back to Step 17...")
for s in range(7, 17):
    print(f"Returning Step {s} -> Step {s+1}...")
    if s == 9:
        click(400, 200, wait=0.5)
    click_continue(wait=1.2)

time.sleep(1.0)
print("\n>>> TEST 6: Verifying Step 17 state after disk modification...")
capture_screen("installer_step17_revisit_invalidated")

# Verify disk read-only integrity before final authorization
disk_hash_during = get_file_hash("disk.img")
print(f"Target disk SHA256 during Step 17: {disk_hash_during}")
if disk_hash_during == disk_hash_before:
    print("SUCCESS: Target disk was NOT modified during Step 17 review!")
else:
    print("WARNING: Disk content changed unexpectedly during Step 17!")

# TEST 7: Re-confirm checkbox, open modal, and click "Authorize & Install"
print("\n>>> TEST 7: Final Authorization: Checkbox -> Modal -> Authorize & Install...")
click(240, 588, wait=1.0) # Checkbox
click(802, 655, wait=1.5) # Begin install -> Open modal
capture_screen("installer_step17_reauthorized_modal")

# Click "Authorize & Install" on modal (x ~ 637, y ~ 466)
print(">>> Clicking 'Authorize & Install' (637, 466)...")
click(637, 466, wait=2.5)
capture_screen("installer_step18_authorized")

time.sleep(2)
qemu.terminate()
print("\n=== Phase 4 Automated Test Run Complete! ===")

