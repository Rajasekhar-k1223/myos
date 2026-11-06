# ELSEA OS – 64-Bit GOP Framebuffer Console Report
**Sprint 4, Phase 2: Native x86-64 Kernel Foundation & UEFI Integration**
**Classification: Kernel Graphics Subsystem Report**
**File Reference: `src/arch/x86_64/drivers/fbconsole64.c`**
**Status: Certified / Implemented**

---

## 1. Executive Summary

Because modern UEFI Class 3 firmware permanently removes legacy VGA text mode (`0xB8000`), all screen output must be rendered directly onto the linear framebuffer discovered via the UEFI Graphics Output Protocol (GOP).

This report documents the implementation of the **ELSEA OS 64-Bit GOP Framebuffer Console (`fbconsole64`)**. The driver operates directly on linear 32-bit pixel memory at `0x80000000`, renders crisp text using an embedded TerminusBold 8x16 bitmap font, manages hardware scrolling, clips coordinates to prevent buffer overruns, and renders kernel diagnostic displays and panic cards.

---

## 2. Framebuffer Geometry & Pixel Architecture

The physical framebuffer is configured by the UEFI bootloader and passed via `boot_info`:

| Parameter | Value | Description |
|---|---|---|
| **Physical Base Address** | `0x0000000080000000` | 2 GiB MMIO boundary |
| **Resolution** | `1280 x 800` | High-definition display mode |
| **Color Depth** | 32 bits per pixel (bpp) | 8-bit Blue, 8-bit Green, 8-bit Red, 8-bit Reserved (`BGRX`) |
| **Scanline Pitch (Stride)** | 5,120 bytes | `1280 * 4 = 5120` (Zero pitch padding) |
| **Total Memory Aperture** | 4,096,000 bytes (~4.0 MiB) | Fully mapped in page tables |

### Direct Pixel Access:
Pixels are written directly using 32-bit linear offsets:
```c
static inline void put_pixel(uint32_t x, uint32_t y, uint32_t color) {
    if (x < g_fb.width && y < g_fb.height) {
        uint32_t *pixel = (uint32_t*)(g_fb.base + (y * g_fb.pitch) + (x * 4));
        *pixel = color;
    }
}
```

---

## 3. Embedded TerminusBold 8x16 Font

To eliminate dependencies on external filesystem assets during early boot, `fbconsole64.c` embeds the high-legibility **TerminusBold 8x16** bitmap font for ASCII characters 32 through 126.
- **Glyph Dimensions:** 8 pixels wide, 16 pixels high.
- **Glyph Representation:** 16 bytes per character (1 bit per pixel, MSB first).
- **Console Grid Capacity:**
  - Columns: `1280 / 8 = 160` characters per row.
  - Rows: `800 / 16 = 50` text rows.

---

## 4. Text Scrolling & Bounds Protection

The console maintains an internal cursor tracking `(cursor_x, cursor_y)`:
1. **Line Feed (`\n`):** Resets `cursor_x = 0` and increments `cursor_y += 1`.
2. **Horizontal Overflow:** When `cursor_x >= 160`, automatically wraps to `cursor_x = 0` and increments `cursor_y`.
3. **Vertical Scrolling:** When `cursor_y >= 50`:
   - An in-place memory shift moves lines 1..49 upward by 16 scanlines (`16 * 5120 = 81,920` bytes per text row).
   - The bottom row (rows 784..799) is erased with the background fill color (`0x000F172A`).
   - `cursor_y` is held at row 49.

---

## 5. Visual Palette & Diagnostic Display

`fbconsole64` implements the modern ELSEA OS visual design palette:

| Element | Hex Color | Color Name | Visual Role |
|---|---|---|---|
| **Background** | `0x000F172A` | Slate-900 | Main terminal backdrop |
| **Header Bar** | `0x001E293B` | Slate-800 | Top status bar background |
| **Accent Divider** | `0x000284C7` | Cyan-600 | Horizontal rule |
| **Normal Text** | `0x00F8FAFC` | Slate-50 | Standard diagnostic prose |
| **Success Status** | `0x0022C55E` | Emerald-500 | `[PASSED]` test badges |
| **Warning Status** | `0x00F59E0B` | Amber-500 | Alerts and firmware cautions |
| **Fatal / Error** | `0x00EF4444` | Rose-500 | `#PF` dumps and panic headers |

---

## 6. Visual Verification (Test I)

During the boot test run, the console initialized at row 4 below the header bar, printed full system telemetry, rendered color badges for all test results, and drew the final certification banner:

```
[TEST-I] Verifying framebuffer console graphics...
[TEST-I] PASSED: Framebuffer console graphics and text rendered
```

A lossless PNG screenshot was captured from the running QEMU instance via QMP screendump and preserved in the artifacts repository:
- Artifact: [`uefi_kernel64_screenshot.png`](file:///home/ubuntu/.gemini/antigravity/brain/d027ff1d-65a5-47cb-a77f-31211c76b5d9/uefi_kernel64_screenshot.png).

