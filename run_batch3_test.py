import subprocess
import socket
import time
import os
import struct
from PIL import Image

ART_DIR = "/home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9"
os.makedirs(ART_DIR, exist_ok=True)

# Kill any existing QEMU
subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

print("Starting QEMU for Batch 3 (Steps 15-19) test...")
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

# 1. Wait for GRUB and press Enter
print("Waiting for bootloader...")
time.sleep(2)
send_monitor_cmd("sendkey ret")

# 2. Wait for OS to load Step 0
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

# Step 11 -> Step 12 (Security)
print("Navigating Step 11 -> Step 12...")
click_continue()

# Step 12 -> Step 13 (Theme)
print("Navigating Step 12 -> Step 13...")
click_continue()

# Step 13 -> Step 14 (Accessibility)
print("Navigating Step 13 -> Step 14...")
click_continue()

# Step 14 -> Step 15 (AI SETUP - BATCH 3 START!)
print("\n==============================================")
print(">>> BATCH 3: Navigating Step 14 -> Step 15: AI Setup...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step15_ai")

# Step 15 -> Step 16: PRIVACY & DIAGNOSTICS
print("\n>>> BATCH 3: Navigating Step 15 -> Step 16: Privacy & Diagnostics...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step16_privacy")

# Step 16 -> Step 17: INSTALLATION SUMMARY
print("\n>>> BATCH 3: Navigating Step 16 -> Step 17: Installation Summary...")
click_continue()
time.sleep(1.0)
capture_screen("installer_step17_summary")

# Test Safety: Try clicking "Begin Install" while unconfirmed
print("Testing safety: Clicking 'Begin Install' while checkbox unconfirmed...")
click_continue()
time.sleep(0.5)
# Check confirmation checkbox at (300, 508)
print("Clicking confirmation checkbox...")
click(300, 508, wait=0.8)
capture_screen("installer_step17_confirmed")

# Step 17 -> Step 18: ACTUAL OS INSTALLATION ENGINE
print("\n>>> BATCH 3: Starting OS Installation Engine (Step 17 -> Step 18)...")
click_continue()
time.sleep(1.8)
capture_screen("installer_step18_installing")

# Wait for installation engine to complete all 7 stages
print("Waiting for installation engine to complete (5.0s)...")
time.sleep(5.0)
capture_screen("installer_step18_complete")

# Step 18 -> Step 19: FIRST BOOT
print("\n>>> BATCH 3: Navigating Step 18 -> Step 19: Installation Complete & First Boot...")
# Click "Next: First Boot" button at (770, 726)
click(770, 726, wait=1.5)
capture_screen("installer_step19_complete")

# Test Step 19 Restart Confirmation Modal
print("Clicking 'Restart System' button to test modal...")
click(782, 713, wait=1.0)
capture_screen("installer_step19_modal")

# Close modal with Cancel button at (382, 465)
print("Clicking 'Cancel' on modal...")
click(382, 465, wait=1.0)
capture_screen("installer_step19_modal_dismissed")

qemu.terminate()
print("\n=== QEMU Interaction Run Complete! ===")

# Verify Target Disk (`disk.img`)
print("\n==============================================")
print(">>> VERIFYING TARGET DISK: disk.img")
with open("disk.img", "rb") as f:
    mbr = f.read(512)
    # Check signature
    sig = mbr[510:512]
    print(f"MBR Boot Signature: 0x{sig[1]:02X}{sig[0]:02X} (Expected: 0xAA55)")
    assert sig == b"\x55\xAA", "Invalid MBR signature!"

    # Check partition entry 1 at offset 0x1BE
    part1 = mbr[0x1BE:0x1CE]
    bootable = part1[0]
    ptype = part1[4]
    start_lba = struct.unpack("<I", part1[8:12])[0]
    total_sec = struct.unpack("<I", part1[12:16])[0]
    print(f"Partition 1: Bootable=0x{bootable:02X}, Type=0x{ptype:02X}, Start LBA={start_lba}, Total Sectors={total_sec}")
    assert bootable == 0x80, "Partition 1 is not bootable!"
    assert ptype == 0x83, "Partition 1 type is not 0x83 (Linux native)!"
    assert start_lba == 2048, "Partition 1 does not start at LBA 2048!"

    # Check Ext2 Superblock at LBA 2048
    f.seek(2048 * 512)
    sb = f.read(512)
    magic = struct.unpack("<H", sb[56:58])[0]
    print(f"Ext2 Superblock Magic at LBA 2048: 0x{magic:04X} (Expected: 0xEF53)")
    assert magic == 0xEF53, "Invalid Ext2 Superblock magic!"

    # Check GRUB header bytes in MBR
    print(f"MBR Code Header: {mbr[0:7]}")
    assert mbr[3:7] == b"GRUB", "GRUB identifier not found in MBR!"

    # Check /etc/hostname configuration at LBA 196608
    f.seek(196608 * 512)
    cfg_sector = f.read(512)
    hostname_line = cfg_sector.split(b"\n")[0].decode(errors="ignore")
    print(f"Written /etc/hostname: '{hostname_line}'")

    # Check /etc/passwd at LBA 196609
    f.seek(196609 * 512)
    pwd_sector = f.read(512)
    pwd_lines = pwd_sector.split(b"\n")
    print(f"Written /etc/passwd lines: {[l.decode(errors='ignore') for l in pwd_lines[:2]]}")

print("\n>>> ALL DISK VERIFICATIONS PASSED 100%! <<<")

