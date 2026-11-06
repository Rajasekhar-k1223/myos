import os
import time
import subprocess
import socket

# Start QEMU
print("Starting QEMU for Phase 3 Capture...")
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

time.sleep(4)

def send_monitor_cmd(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect("/tmp/qemu-monitor.sock")
    s.recv(1024)
    s.sendall((cmd + "\n").encode())
    time.sleep(0.5)
    res = s.recv(4096).decode()
    s.close()
    return res

def dump_screen(name):
    print(f"Capturing {name}...")
    send_monitor_cmd(f"screendump {name}.ppm")
    time.sleep(1)
    os.system(f"python3 -c 'from PIL import Image; Image.open(\"{name}.ppm\").save(\"/home/ubuntu/.gemini/antigravity-ide/brain/6252f0f6-4b6e-4d22-a54b-c54ae4ad8127/{name}.png\")'")

# Step 1
time.sleep(15)
dump_screen("installer_p3_step1")

# Step 1 -> Step 2
send_monitor_cmd("mouse_move 740 550")
send_monitor_cmd("mouse_button 1")
send_monitor_cmd("mouse_button 0")
time.sleep(2)
dump_screen("installer_p3_step2")

# Step 2 -> Step 3
send_monitor_cmd("mouse_move 740 550")
send_monitor_cmd("mouse_button 1")
send_monitor_cmd("mouse_button 0")
time.sleep(2)
dump_screen("installer_p3_step3")

# Step 3 -> Step 4
send_monitor_cmd("mouse_move 740 550")
send_monitor_cmd("mouse_button 1")
send_monitor_cmd("mouse_button 0")
time.sleep(2)
dump_screen("installer_p3_step4")

# Step 4 -> Step 5
send_monitor_cmd("mouse_move 740 550")
send_monitor_cmd("mouse_button 1")
send_monitor_cmd("mouse_button 0")
time.sleep(5)
dump_screen("installer_p3_step5")

qemu.terminate()
print("Done!")
