# ELSEA OS – Sprint 4 Phase 5 Report 04: Framebuffer & Surface Management

## 1. Overview

In Sprint 4 Phase 5, ELSEA OS implements a high-performance double-buffered surface pipeline connecting userspace composition in Ring 3 to the physical GOP framebuffer managed in Ring 0.

---

## 2. Framebuffer Architecture & Surface Pipeline

```
+----------------------------------------------------------------+
|                 Ring 3 Userspace (desktop64.elf)               |
|                                                                |
|  +-----------------------------+                               |
|  |     LVGL v8 Scene Graph     |                               |
|  +--------------+--------------+                               |
|                 | (Invalidation)                               |
|                 v                                              |
|  +-----------------------------+                               |
|  |   40-line Draw Buffer       | (40 lines x 1280 px x 4 B)    |
|  +--------------+--------------+                               |
|                 |                                              |
|                 | sys_gfx_present(x, y, w, h, buf)             |
+-----------------|----------------------------------------------+
                  | (Syscall vector 22)
+-----------------v----------------------------------------------+
|                 Ring 0 Kernel Space                            |
|                                                                |
|  +-----------------------------+                               |
|  |   PML4 Address Validation   |                               |
|  +--------------+--------------+                               |
|                 |                                              |
|                 v                                              |
|  +-----------------------------+                               |
|  |  Direct-Mapped GOP Frame-   | (e.g. 0x80000000 physical)    |
|  |  buffer (1280x800x32 bpp)   |                               |
|  +-----------------------------+                               |
+----------------------------------------------------------------+
```

---

## 3. Surface Properties and Resolution Discovery

1. **Resolution Discovery**:
   - `BOOTX64.EFI` negotiates GOP resolution during boot (default 1280x800, 1024x768, or hardware native).
   - Framebuffer parameters (`base`, `size`, `width`, `height`, `pitch`, `pixel_format`) are encapsulated in `elsea_uefi_boot_info_t` passed in `RDI` to `kernel_main_64()`.
2. **Userspace Resolution Interrogation**:
   - `/bin/desktop64.elf` queries display geometry via `sys_gfx_info(&info)`.
   - LVGL's display driver dynamically registers with `hor_res = info.width` and `ver_res = info.height`.

---

## 4. Partial Rendering & Dirty Rect Optimization

Full-screen blitting at 1280x800x4 bytes requires 4.096 MB per frame. Refreshing the entire screen on every clock tick or cursor movement creates unnecessary CPU load.
To achieve smooth interactive frame rates:
- LVGL divides dirty widgets into minimal rectangular bounding boxes.
- Only dirty rectangles (`disp_flush`) are passed to `sys_gfx_present()`.
- Typical updates (e.g., ticking digital clock or blinking cursor) transfer under 10 KB per update, keeping CPU utilization in QEMU below 3%.

