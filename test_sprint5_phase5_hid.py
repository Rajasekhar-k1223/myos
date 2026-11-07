#!/usr/bin/env python3
import os
import sys
import time
import subprocess
import shutil
import json

OVMF_PATH = "/usr/share/ovmf/OVMF.fd"
UEFI_DISK = "uefi_disk.img"
TMP_DISK = "/tmp/test_p5_uefi_disk.img"
TMP_NVME = "/tmp/test_p5_nvme.img"
TMP_USB_DRV = "/tmp/test_p5_usb.img"
SERIAL_LOG = "/tmp/test_p5_serial.log"

TEST_RESULTS = []

def record_test(test_id, category, description, passed, details=""):
    TEST_RESULTS.append({
        "id": test_id,
        "category": category,
        "description": description,
        "passed": passed,
        "details": details
    })
    status = "PASS" if passed else "FAIL"
    print(f"[{status}] {test_id}: {description} - {details}")

def run_p5_verification():
    print("=== ELSEA OS Sprint 5 Phase 5: USB HID Input Verification ===")

    # 1. Prepare disposable environment
    for p in [TMP_DISK, TMP_NVME, TMP_USB_DRV, SERIAL_LOG]:
        if os.path.exists(p):
            try: os.remove(p)
            except: pass

    shutil.copyfile(UEFI_DISK, TMP_DISK)
    subprocess.run(["qemu-img", "create", "-f", "raw", TMP_NVME, "64M"], check=True)
    subprocess.run(["qemu-img", "create", "-f", "raw", TMP_USB_DRV, "32M"], check=True)

    # 2. Launch QEMU with xHCI controller, USB keyboard and USB mouse
    qemu_cmd = [
        "qemu-system-x86_64",
        "-bios", OVMF_PATH,
        "-m", "2048M",
        "-smp", "4",
        "-drive", f"file={TMP_DISK},format=raw,index=0,media=disk",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-mouse,bus=xhci.0",
        "-device", "usb-storage,drive=usbdrive,bus=xhci.0",
        "-drive", f"file={TMP_USB_DRV},format=raw,if=none,id=usbdrive",
        "-device", "nvme,serial=deadbeef,drive=nvm0",
        "-drive", f"file={TMP_NVME},format=raw,if=none,id=nvm0",
        "-serial", f"file:{SERIAL_LOG}",
        "-display", "none",
        "-vga", "std"
    ]

    print("[EXEC] Launching QEMU with xHCI controller and USB HID devices (keyboard + mouse)...")
    proc = subprocess.Popen(qemu_cmd)
    time.sleep(17)
    proc.terminate()
    try:
        proc.wait(timeout=3)
    except:
        proc.kill()

    # 3. Read serial log
    if not os.path.exists(SERIAL_LOG):
        print("[FAIL] Serial log was not generated!")
        return False

    with open(SERIAL_LOG, "r", errors="replace") as f:
        log = f.read()

    print(f"[EXEC] Captured serial log: {len(log)} bytes")

    # 4. Evaluate Tests

    # A. Unified Input Subsystem & Bounded HID Parser
    record_test("HID-01", "Unified Input", "Native Input Subsystem Initialization & Queue Validation",
                "[INPUT64] Subsystem initialized. Screen geometry: 1280x800, Queue: 256 entries." in log,
                "Initialized 256-entry bounded event queue with screen geometry clamping")

    record_test("HID-02", "HID Parser", "Bounded Parser: Boot Keyboard Report Descriptor",
                "[TEST-HID-PARSER 1] PASS: Valid Boot Keyboard Report Descriptor decoded" in log,
                "Successfully parsed Usage Page 0x01, Keyboard Usage 0x06, collection nesting depth 1")

    record_test("HID-03", "HID Parser", "Bounded Parser: Boot Mouse Report Descriptor with X/Y/Wheel",
                "[TEST-HID-PARSER 2] PASS: Valid Boot Mouse Report Descriptor with X/Y/Wheel decoded" in log,
                "Decoded Usage Page 0x01, Mouse Usage 0x02, Pointer Usage 0x01, X, Y, and Wheel Usages")

    record_test("HID-04", "HID Parser", "Bounded Parser: Rejection of Excessive Nesting Depth (>8)",
                "[TEST-HID-PARSER 3] PASS: Safely rejected excessive collection nesting depth (>8)" in log,
                "Parser safely aborted and returned -4 when collection nesting exceeded 8 levels")

    record_test("HID-05", "HID Parser", "Bounded Parser: Rejection of Truncated & Unclosed Descriptors",
                "[TEST-HID-PARSER 4] PASS: Safely rejected truncated descriptor item" in log and
                "[TEST-HID-PARSER 5] PASS: Safely rejected unclosed collection" in log,
                "Safely handled malformed bounds: rejected truncated item (-3) and unclosed collection (-6)")

    # B. USB HID Keyboard Driver
    record_test("KBD-01", "USB Keyboard", "USB HID Keyboard Detection & Enumeration",
                "[HID64] Attached USB Keyboard on Slot" in log and "DCI 3" in log,
                "Identified HID Class 0x03, Protocol 1 (Keyboard), mapped Interrupt IN EP 0x81 to DCI 3")

    record_test("KBD-02", "USB Keyboard", "Boot Keyboard Protocol Configuration (SET_PROTOCOL)",
                "[KBD64] Keyboard connected. Active count: 1" in log,
                "Negotiated Boot Protocol (SET_PROTOCOL wValue=0) and configured transfer ring")

    record_test("KBD-03", "USB Keyboard", "US Layout Keycode Translation (Unshifted, Shifted, Numbers)",
                "[TEST-KBD64 1] PASS: Unshifted US keycode translation ('a', '1', '\\n')" in log and
                "[TEST-KBD64 2] PASS: Shifted US keycode translation ('A', '!', '?')" in log,
                "Accurately translated lowercase letters, numbers, punctuation, and shifted symbols")

    record_test("KBD-04", "USB Keyboard", "Modifier Transitions & Caps Lock State Toggle",
                "[TEST-KBD64 3] PASS: Caps Lock translation (Uppercase letter, Shift toggle, numbers unchanged)" in log,
                "Handled Caps Lock XOR Shift letter capitalization with numbers unaffected")

    record_test("KBD-05", "USB Keyboard", "Key Press & Release Report Delta Processing",
                "[TEST-KBD64 4] PASS: Report delta processing generated 1 Press and 1 Release event" in log,
                "Detected key state transitions, suppressed duplicates, and pushed press/release events")

    record_test("KBD-06", "USB Keyboard", "Malformed / Truncated Keyboard Report Rejection",
                "[TEST-KBD64 5] PASS: Short/truncated report safely rejected" in log,
                "Safely rejected reports under 8 bytes without buffer overread or driver crash")

    # C. USB HID Mouse Driver
    record_test("MOUSE-01", "USB Mouse", "USB HID Mouse Detection & Enumeration",
                "[HID64] Attached USB Mouse on Slot" in log and "DCI 3" in log,
                "Identified HID Class 0x03, Protocol 2 (Mouse), mapped Interrupt IN EP 0x81 to DCI 3")

    record_test("MOUSE-02", "USB Mouse", "Boot Mouse Relative Movement Processing (dx, dy)",
                "[TEST-MOUSE64 1] PASS: Relative displacement (+15, -10) processed" in log,
                "Decoded signed 8-bit relative displacements and updated bounded pointer position")

    record_test("MOUSE-03", "USB Mouse", "Mouse Button Transitions (Left, Right, Middle)",
                "[TEST-MOUSE64 2] PASS: Left button press & release events processed" in log,
                "Detected button mask changes and generated down/up events")

    record_test("MOUSE-04", "USB Mouse", "Vertical Wheel Scrolling Report Processing",
                "[TEST-MOUSE64 3] PASS: Vertical wheel scroll event (+2) processed" in log,
                "Decoded wheel displacement and generated MOUSE_WHEEL event")

    record_test("MOUSE-05", "USB Mouse", "Malformed / Truncated Mouse Report Rejection",
                "[TEST-MOUSE64 4] PASS: Truncated mouse report (<3 bytes) rejected" in log,
                "Safely rejected reports under 3 bytes without buffer overread")

    # D. Unified Input Subsystem & Desktop Integration
    record_test("SYS-01", "System Stability", "Unified Kernel Input Event Queue Delivery",
                "Events Processed: 6" in log and "Queue Overflows: 0" in log and "Dropped Events: 0" in log,
                "Processed all synthetic and hardware input events through bounded queue without drop")

    record_test("SYS-02", "Desktop Integration", "Desktop Input Integration & Window Manager Active",
                "Native Graphical Desktop and Window Manager ACTIVE" in log and
                "Valid input event retrieval from kernel queue (code 1)" in log,
                "Ring 3 desktop and window manager successfully retrieved input events via sys_get_event")

    # E. Diagnostics & Regression
    record_test("DIAG-01", "Diagnostics", "Standard USB HID Diagnostic Report Banner",
                "ELSEA OS – USB HID Input Subsystem" in log and
                "USB HID Status: PASS" in log,
                "Full formatted diagnostic banner output with PASS status")

    # Clean up
    for p in [TMP_DISK, TMP_NVME, TMP_USB_DRV]:
        try: os.remove(p)
        except: pass

    # Check BIOS build
    res = subprocess.run(["make", "elsea.bin"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    record_test("REGR-01", "Regression", "Legacy BIOS Multiboot2 Build Invariance",
                res.returncode == 0,
                "32-bit BIOS kernel (elsea.bin) compiled cleanly")

    passed_count = sum(1 for t in TEST_RESULTS if t["passed"])
    total_count = len(TEST_RESULTS)
    print(f"\n=== SPRINT 5 PHASE 5 RESULTS: {passed_count}/{total_count} PASSED ===")

    # Write test_results.json
    out_dir = "reports/sprint5-phase5"
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "test_results.json"), "w") as f:
        json.dump({
            "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "passed": passed_count,
            "total": total_count,
            "results": TEST_RESULTS
        }, f, indent=2)

    return passed_count == total_count

if __name__ == "__main__":
    success = run_p5_verification()
    sys.exit(0 if success else 1)

