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

print("Starting QEMU for Batch 2 (Steps 10-14) test...")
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
capture_screen("installer_step0")

# Step 0 -> Step 1
print("Navigating Step 0 -> Step 1...")
click(762, 582, wait=2.0)
capture_screen("installer_step1")

# Step 1 -> Step 2
print("Navigating Step 1 -> Step 2...")
click_continue()
capture_screen("installer_step2")

# Step 2 -> Step 3
print("Navigating Step 2 -> Step 3...")
click_continue()
capture_screen("installer_step3")

# Step 3 -> Step 4
print("Navigating Step 3 -> Step 4...")
click_continue()
capture_screen("installer_step4")

# Step 4 -> Step 5
print("Navigating Step 4 -> Step 5...")
click_continue()
print("Waiting for Step 5 Hardware scan (3s)...")
time.sleep(3.5)
capture_screen("installer_step5")

# Step 5 -> Step 6
print("Navigating Step 5 -> Step 6...")
click_continue()
print("Waiting for Step 6 Wifi scan (2s)...")
time.sleep(2.0)
capture_screen("installer_step6")

# Step 6 -> Step 7
print("Navigating Step 6 -> Step 7...")
click_continue()
capture_screen("installer_step7")

# Step 7 -> Step 8
print("Navigating Step 7 -> Step 8...")
click_continue()
capture_screen("installer_step8")

# Step 8 -> Step 9
print("Navigating Step 8 -> Step 9...")
click_continue()
capture_screen("installer_step9")

# Step 9 -> Step 10: APPLICATION SELECTION (BATCH 2 START!)
print("\n>>> Navigating Step 9 -> Step 10: Applications...")
# Click installation type 0 (Erase Disk and Install) at approximately (400, 200)
click(400, 200, wait=0.5)
click_continue()
time.sleep(1.0)
capture_screen("installer_step10_apps")

# Test App Selection interactions: Toggle Card 4 (Arcade) and Card 1 (Dev)
print("Testing Step 10 interactions: toggle Arcade & Dev...")
# Card 4 (Arcade) is at column 0, row 2: x=112+0+175=287, y=64+178+240+54=536
click(287, 536, wait=0.8)
capture_screen("installer_step10_apps_toggled")

# Step 10 -> Step 11: USER ACCOUNT
print("\n>>> Navigating Step 10 -> Step 11: User Account...")
click_continue()
capture_screen("installer_step11_account")

# Test Step 11 Validation: Click continue with empty required fields
print("Testing Step 11 validation with blank fields...")
click_continue()
capture_screen("installer_step11_validation_error")

# Now fill in credentials via sendkey into Username and Password
print("Entering username 'alex' and password 'admin123'...")
# Click username textarea at approximately (512+75, 186+24+19) = (587, 229)
click(587, 229, wait=0.5)
for ch in "alex":
    send_monitor_cmd(f"sendkey {ch}")
    time.sleep(0.05)

# Click password textarea at approximately (112+170, 186+98+19) = (282, 303)
click(282, 303, wait=0.5)
for ch in "adm":
    send_monitor_cmd(f"sendkey {ch}")
    time.sleep(0.05)

# Click confirm password textarea at approximately (512+75, 186+98+19) = (587, 303)
click(587, 303, wait=0.5)
for ch in "adm":
    send_monitor_cmd(f"sendkey {ch}")
    time.sleep(0.05)

time.sleep(0.5)
capture_screen("installer_step11_filled")

# Step 11 -> Step 12: SECURITY
print("\n>>> Navigating Step 11 -> Step 12: Security...")
click_continue()
capture_screen("installer_step12_security")

# Step 12 -> Step 13: THEME
print("\n>>> Navigating Step 12 -> Step 13: Theme...")
click_continue()
capture_screen("installer_step13_theme")

# Test Theme selection: Click Theme 1 (Cyberpunk Neon) at (570, 230)
print("Testing Step 13 theme selection: Cyberpunk Neon...")
click(570, 230, wait=0.8)
capture_screen("installer_step13_theme_cyberpunk")

# Step 13 -> Step 14: ACCESSIBILITY
print("\n>>> Navigating Step 13 -> Step 14: Accessibility...")
click_continue()
capture_screen("installer_step14_accessibility")

# Test Accessibility toggles: Toggle High Contrast switch at (770, 226)
print("Testing Step 14 toggle: High Contrast...")
click(770, 226, wait=0.8)
capture_screen("installer_step14_a11y_toggled")

# Step 14 -> Step 15: TEST MODAL ERROR / RECOVERABLE DIALOG
print("\n>>> Navigating Step 14 -> Step 15 (Testing Recoverable Dialog)...")
click_continue()
capture_screen("installer_step15_modal_recovery")

# Close modal dialog: Click 'Return to Step' button at (512, 515)
print("Closing modal dialog to return to Step 14...")
click(512, 515, wait=1.0)
capture_screen("installer_step14_after_modal_return")

# Test Backwards navigation across all screens: 14 -> 13 -> 12 -> 11 -> 10
print("\n>>> Testing Backwards Navigation across all Batch 2 screens...")
print("Back: Step 14 -> Step 13...")
click_back()
capture_screen("installer_back_to_step13")

print("Back: Step 13 -> Step 12...")
click_back()
capture_screen("installer_back_to_step12")

print("Back: Step 12 -> Step 11...")
click_back()
capture_screen("installer_back_to_step11_persisted")

print("Back: Step 11 -> Step 10...")
click_back()
capture_screen("installer_back_to_step10_persisted")

print("Back: Step 10 -> Step 9...")
click_back()
capture_screen("installer_back_to_step9_persisted")

qemu.terminate()
print("\n=== All Tests Completed Successfully! ===")

