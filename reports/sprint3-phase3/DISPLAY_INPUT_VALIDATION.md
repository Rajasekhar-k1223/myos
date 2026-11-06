# ELSEA OS – Display & Input Subsystem Validation Report
**Sprint 3, Phase 3: Physical Hardware Compatibility & Bare-Metal Boot Validation**
**Date:** 2026-11-06  
**Branch:** `feature/elsea-hardware-validation`  
**Base Release:** `release/elsea-os-rc1` (commit `1c8ab53`)  
**Status:** **AUDITED & CLASSIFIED (QEMU VALIDATED / HARDWARE INCOMPATIBLE)**

---

## 1. Executive Summary

This report analyzes the display and human interface device (HID) input architecture of ELSEA OS 1.0.4.

A primary engineering requirement of Sprint 3 Phase 3 is the strict architectural distinction between **VBE (VESA BIOS Extensions)** and **UEFI GOP (Graphics Output Protocol)**. ELSEA OS currently runs on Legacy BIOS systems where GRUB switches video modes via 16-bit real-mode VBE INT 10h calls before entering protected mode. The kernel receives the resulting linear framebuffer parameters via Multiboot2 tags. 

On input, ELSEA OS relies strictly on legacy Intel 8042 PS/2 controller ports (`0x60` and `0x64`). Modern physical hardware (such as Intel Meteor Lake and recent OEM platforms) does not support VBE INT 10h and possesses no physical 8042 PS/2 keyboard or mouse controllers.

---

## 2. Display Subsystem Architecture: VBE vs GOP

```
+-----------------------------------------------------------------------------------+
|                        DISPLAY INITIALIZATION PIPELINE                            |
+-----------------------------------------------------------------------------------+
|  [ Legacy BIOS Boot Path - CURRENT IMPLEMENTATION ]                               |
|  Firmware (16-bit) -> GRUB i386-pc -> VBE INT 10h (AX=0x4F02) -> LFB Allocated    |
|       |                                                                           |
|       +--> Multiboot2 Framebuffer Tag (tag type 8)                                 |
|                 |                                                                 |
|                 v                                                                 |
|  ELSEA OS Kernel (32-bit Protected Mode) -> vesa_init() -> Paging maps LFB -> LVGL|
+-----------------------------------------------------------------------------------+
|  [ UEFI Boot Path - REQUIRED FOR MODERN HARDWARE (Sprint 4) ]                     |
|  UEFI Firmware (64-bit) -> EFI System Partition -> BOOTX64.EFI                     |
|       |                                                                           |
|       +--> Locate EFI_GRAPHICS_OUTPUT_PROTOCOL (GOP) -> SetMode() -> LFB Base     |
|                 |                                                                 |
|                 v                                                                 |
|  ExitBootServices() -> Kernel entry with GOP Framebuffer parameters               |
+-----------------------------------------------------------------------------------+
```

### 2.1 The VBE Architectural Standard
1. **Mechanism:** In Legacy BIOS mode, the firmware or option ROM exposes VESA BIOS Extensions via interrupt `0x10`. GRUB executes in real mode, issues `INT 10h, AX=4F02h`, sets mode `0x118` or `0x144` with bit 14 set (`Linear Framebuffer Select`), and switches the video adapter to linear flat-memory mode.
2. **Handoff:** GRUB creates a Multiboot2 framebuffer tag (`struct mb2_tag_framebuffer`) containing:
   - `framebuffer_addr`: 32-bit/64-bit physical address of the video RAM (e.g., `0xFD000000`).
   - `framebuffer_pitch`: Number of bytes per scanline (e.g., `4096` bytes for 1024 pixels at 4 bytes/pixel).
   - `framebuffer_width`: Horizontal pixels (`1024`).
   - `framebuffer_height`: Vertical scanlines (`768`).
   - `framebuffer_bpp`: Bits per pixel (`32` for ARGB/XRGB 8:8:8:8).
   - `framebuffer_type`: `1` (Direct RGB color).
3. **Kernel Consumption:** In `src/kernel.c` and `src/vesa.c`, `vesa_init()` records these dimensions, and `src/paging.c` maps the physical range into the kernel page table directory so the CPU can write pixel buffers directly.
4. **Distinction from GOP:** GOP is an object-oriented C protocol defined by the UEFI specification. It does not exist in Legacy BIOS and cannot be called via interrupts. While some internal kernel log strings informally read `"GOP/VBE"`, the actual underlying firmware service utilized by ELSEA OS 1.0.4 is **100% VBE**.

### 2.2 Physical Hardware Incompatibility
Modern physical computers running pure UEFI (Class 3) do not load Legacy VBE video option ROMs. Without a UEFI loader utilizing EFI GOP protocols, modern hardware cannot initialize the display adapter for ELSEA OS.

---

## 3. LVGL v8 Graphical Rendering Pipeline

### 3.1 Display Driver Integration (`src/lv_port_disp.c`)
- **Resolution:** 1024x768 pixels, 32-bit color depth (`LV_COLOR_DEPTH 32`).
- **Buffer Allocation:** LVGL allocates display draw buffers in system RAM (`kmalloc`).
- **Flush Callback (`disp_flush`):** When LVGL finishes rendering an invalidated rectangle, `disp_flush` copies the calculated pixel buffer to the linear framebuffer memory via `vesa_draw_rect` or direct memory blits:
  ```c
  vesa_blit_buffer(area->x1, area->y1, width, height, color_p);
  lv_disp_flush_ready(disp_drv);
  ```
- **Performance:** Rendering is performed entirely via CPU software rasterization (no 2D GPU acceleration hardware is used). Double-buffering prevents screen tearing during window motion.

---

## 4. Human Interface Devices (Keyboard & Mouse)

### 4.1 PS/2 Keyboard Implementation (`src/keyboard.c`)
- **Controller Interface:** Intel 8042 Keyboard Controller.
  - Data Port: `0x60`
  - Status/Command Port: `0x64`
- **Interrupt:** Connected to PIC IRQ 1 (remapped to CPU Interrupt Vector 33).
- **Driver Logic:**
  - Reads scan codes from Port `0x60`.
  - Translates Make/Break scan codes into ASCII / Unicode characters.
  - Pushes characters into a FIFO ring buffer (`keyboard_poll_char`).
  - Integrated into LVGL via `src/lv_port_indev.c`.

### 4.2 PS/2 Mouse Implementation (`src/mouse.c`)
- **Controller Interface:** Intel 8042 Auxiliary Device Port.
- **Interrupt:** Connected to PIC IRQ 12 (remapped to CPU Interrupt Vector 44).
- **Initialization Sequence:**
  - Enables auxiliary device via Command Port `0x64` (`0xA8`).
  - Sends defaults (`0xF6`).
  - Negotiates Microsoft IntelliMouse protocol (sample rate sequence `200` -> `100` -> `80` followed by `0xF2` ID read). If device ID `3` is returned, the 4-byte wheel packet format is activated.
  - Enables packet streaming (`0xF4`).
- **Packet Processing:** Decodes relative X/Y movement, clamps coordinates to screen bounds (`0` to `1023`, `0` to `767`), tracks button states (Left, Right, Middle), and updates LVGL cursor coordinates.

### 4.3 Modern Physical Input Barrier
1. **Extinction of 8042 PS/2 Hardware:** Modern Intel/AMD platforms, laptops, and motherboards omit physical 8042 keyboard/mouse controllers entirely.
2. **USB & I2C HID Exclusivity:** Modern keyboards and touchpads operate as USB HID devices connected to an **xHCI (eXtensible Host Controller Interface)** or via **I2C SoC buses** in laptops.
3. **Legacy Emulation Absence:** While older BIOS motherboards featured System Management Mode (SMM) USB Legacy Emulation (which trapped port `0x60/0x64` I/O to simulate PS/2), modern UEFI Class 3 firmware has eliminated SMM PS/2 emulation.
4. **Result:** On a modern physical PC, ELSEA OS would receive zero keyboard interrupts and zero mouse motion packets. Native USB xHCI stack implementation is required for modern physical input.

---

## 5. Validation Summary

| Component | Status | Verification Evidence |
|---|---|---|
| **VBE Linear Framebuffer** | **QEMU Validated** | Verified in QEMU with `-vga std` / `-vga cirrus`. Clean 1024x768 rendering. |
| **UEFI GOP Framebuffer** | **Unsupported by Architecture** | Firmware protocol not implemented in 32-bit BIOS kernel. |
| **LVGL v8 Desktop Rendering** | **QEMU Validated** | Composite desktop, windows, widgets render without artifacts. |
| **PS/2 8042 Keyboard** | **QEMU Validated** | Keys register, typing in terminal/installer fully operational in QEMU. |
| **PS/2 Mouse (IntelliMouse)** | **QEMU Validated** | Smooth cursor tracking, left/right clicks operational in QEMU. |
| **Physical Bare-Metal Input** | **Blocked by unavailable hardware** | Modern Meteor Lake hardware lacks 8042 controller and VBE BIOS. |
