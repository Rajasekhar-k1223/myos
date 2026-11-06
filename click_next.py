import socket
import time
from PIL import Image

def qemu_cmd(cmd, wait=0.5):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(5)
        s.connect("/tmp/qemu-monitor.sock")
        resp = s.recv(1024)
        s.sendall((cmd + "\n").encode())
        time.sleep(wait)
        try:
            resp = s.recv(4096)
        except:
            pass
        s.close()
        return resp
    except Exception as e:
        print(f"ERR {cmd}: {e}")
        return b""

def screenshot(path):
    qemu_cmd(f"screendump {path}", wait=1.5)

def save(src, dst):
    try:
        img = Image.open(src)
        img.save(dst)
        print(f"Saved: {dst}")
        return img.size
    except Exception as e:
        print(f"Error: {e}")
        return None

ART = "/home/ubuntu/.gemini/antigravity-ide/brain/6252f0f6-4b6e-4d22-a54b-c54ae4ad8127"

# QEMU is running. Screenshot to see current state.
screenshot("/tmp/current.ppm")
size = save("/tmp/current.ppm", f"{ART}/installer_boot.png")
print(f"Screen size: {size}")

# The USB tablet device provides absolute coordinates matching the guest screen.
# The QEMU monitor mouse_move sends coordinates in the guest framebuffer space.
# Guest resolution: 1024x768
# 
# From the installer_boot screenshot we can see the welcome dialog clearly.
# The "Next ->" button is at approximately pixel (779, 591) in the 1024x768 guest screen.
#
# However the QEMU window also renders a toolbar. The actual usable area
# starts at the QEMU window border. With USB tablet, mouse_move uses
# absolute coordinates IN THE GUEST (not the host window).

# Let's try directly clicking at the "Next ->" button position
# The button appears at bottom-right of the installer dialog
# Dialog is centered: x=168 to 848, y=140 to 635
# "Next ->" button: width=~110, height=~42, aligned bottom-right
# So button center is at roughly: x=780, y=591

print("Current state captured. Now clicking Next->...")

# Move to exact center of Next-> button 
qemu_cmd("mouse_move 779 591", wait=0.5)
time.sleep(0.3)
# Click
qemu_cmd("mouse_button 1", wait=0.2)
time.sleep(0.1)
qemu_cmd("mouse_button 0", wait=0.2)
time.sleep(0.5)

# Verify click landed somewhere (check screenshot)
screenshot("/tmp/after_click1.ppm")
img = Image.open("/tmp/after_click1.ppm")
img.save(f"{ART}/installer_click1.png")
print("After click 1 saved")
time.sleep(6)

# Try a wider scan if click didn't register — try slightly lower position
screenshot("/tmp/after_wait.ppm")
img = Image.open("/tmp/after_wait.ppm")
img.save(f"{ART}/installer_step1.png")
print("Final screenshot saved")
