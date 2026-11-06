import subprocess
import socket
import time

def qemu_cmd(cmd):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(3)
        s.connect("/tmp/qemu-monitor.sock")
        s.recv(1024)
        s.sendall((cmd + "\n").encode())
        time.sleep(0.4)
        try: s.recv(4096)
        except: pass
        s.close()
    except Exception as e:
        print(f"ERR {cmd}: {e}")

def screenshot(path):
    qemu_cmd(f"screendump {path}")
    time.sleep(1.5)

def save(src, dst):
    from PIL import Image
    try:
        img = Image.open(src)
        img.save(dst)
        print(f"Saved: {dst}")
    except Exception as e:
        print(f"Error saving {src}: {e}")

ART = "/home/ubuntu/.gemini/antigravity-ide/brain/6252f0f6-4b6e-4d22-a54b-c54ae4ad8127"

subprocess.run(["killall", "-9", "qemu-system-i386"], stderr=subprocess.DEVNULL)
time.sleep(1)

print("Starting QEMU...")
f = open("/tmp/qemu_log.txt", "w")
p = subprocess.Popen(["make", "run"], stdin=subprocess.PIPE,
                     stdout=f, stderr=f)

print("Waiting 30s for OS to fully boot to welcome screen...")
time.sleep(3)
# Send enter to bypass GRUB immediately
qemu_cmd("sendkey ret")
time.sleep(27)

screenshot("/tmp/boot.ppm")
save("/tmp/boot.ppm", f"{ART}/installer_boot.png")

# Click "Next ->" button using mouse
# Welcome dialog: ~168-848px wide, 140-635px tall (inside 1024x768 screen)
# "Next ->" button is at approximately (779, 591) in the 1024x768 framebuffer
print("Clicking Next-> via mouse...")
qemu_cmd("mouse_move 779 591")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(7)  # Wait for Step1 to render (loads 120 flags)

screenshot("/tmp/step1.ppm")
save("/tmp/step1.ppm", f"{ART}/installer_step1.png")

# Now click the "Continue" button on Step 1.
# Button is at bottom right (-40, -40), size 140x42.
# Center is roughly (914, 707).
print("Clicking Continue via mouse...")
qemu_cmd("mouse_move 914 707")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(4)  # Wait for Step 2 to render

screenshot("/tmp/step2.ppm")
save("/tmp/step2.ppm", f"{ART}/installer_step2.png")

# Step 2 -> Step 3
print("Clicking Continue on Step 2...")
qemu_cmd("mouse_move 572 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(3)
screenshot("/tmp/step3.ppm")
save("/tmp/step3.ppm", f"{ART}/installer_step3.png")

# Step 3 -> Step 4
print("Clicking Continue on Step 3...")
qemu_cmd("mouse_move 832 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(3)
screenshot("/tmp/step4.ppm")
save("/tmp/step4.ppm", f"{ART}/installer_step4.png")

# Step 4 -> Step 5
print("Clicking Accept & Continue on Step 4...")
qemu_cmd("mouse_move 702 694")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(5)
screenshot("/tmp/step5.ppm")
save("/tmp/step5.ppm", f"{ART}/installer_step5.png")

print("Done!")

# Step 5 -> Step 6
print("Clicking Continue on Step 5...")
qemu_cmd("mouse_move 802 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(4)
screenshot("/tmp/step6.ppm")
save("/tmp/step6.ppm", f"{ART}/installer_step6.png")

# Step 6 -> Step 7
print("Clicking Continue on Step 6...")
qemu_cmd("mouse_move 802 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(1)
screenshot("/tmp/step7.ppm")
save("/tmp/step7.ppm", f"{ART}/installer_step7.png")

# Step 7 -> Step 8
print("Clicking Continue on Step 7...")
qemu_cmd("mouse_move 802 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(1)
screenshot("/tmp/step8.ppm")
save("/tmp/step8.ppm", f"{ART}/installer_step8.png")

# Step 8 -> Step 9
print("Clicking Continue on Step 8...")
qemu_cmd("mouse_move 802 644")
time.sleep(0.3)
qemu_cmd("mouse_button 1")
time.sleep(0.15)
qemu_cmd("mouse_button 0")
time.sleep(1)
screenshot("/tmp/step9.ppm")
save("/tmp/step9.ppm", f"{ART}/installer_step9.png")

print("Done with Phase 2 Batch 1!")
