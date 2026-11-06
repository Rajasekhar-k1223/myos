#include "gfx64.h"
#include "../memory/vmm64.h"
#include "../cpu/cpu64.h"
#include "serial64.h"
#include <string.h>

static uint32_t* g_fb_base = NULL;
static uint32_t  g_fb_width = 1280;
static uint32_t  g_fb_height = 800;
static uint32_t  g_fb_pitch = 5120;
static uint32_t  g_fb_bpp = 32;

void gfx64_init(const elsea_uefi_boot_info_t* bi) {
    if (!bi || !bi->fb_base || bi->fb_width == 0 || bi->fb_height == 0) return;
    g_fb_base   = (uint32_t*)bi->fb_base;
    g_fb_width  = bi->fb_width;
    g_fb_height = bi->fb_height;
    g_fb_pitch  = bi->fb_pitch;
    g_fb_bpp    = 32;

    serial64_printf("[GFX64] Graphics subsystem initialized: %dx%d (%d bpp, pitch %d, base 0x%x)\n",
                    g_fb_width, g_fb_height, g_fb_bpp, g_fb_pitch, bi->fb_base);
}

void gfx64_get_info(elsea_gfx_info_t* out_info) {
    if (!out_info) return;
    out_info->width  = g_fb_width;
    out_info->height = g_fb_height;
    out_info->pitch  = g_fb_pitch;
    out_info->bpp    = g_fb_bpp;
    out_info->format = 0; /* ARGB8888 */
}

int gfx64_present(const elsea_gfx_present_t* req, bool is_user_call) {
    if (!g_fb_base || !req || !req->buffer) return -14; /* -EFAULT */
    if (req->width == 0 || req->height == 0) return 0;

    /* Bounds check against screen geometry */
    if (req->x >= g_fb_width || req->y >= g_fb_height) return -22; /* -EINVAL */
    if (req->x + req->width > g_fb_width || req->y + req->height > g_fb_height) return -22;

    uint32_t row_bytes = req->width * 4;
    uint32_t src_pitch = req->pitch ? req->pitch : row_bytes;
    if (src_pitch < row_bytes) return -22;

    size_t total_buffer_bytes = (size_t)req->height * src_pitch;

    if (is_user_call) {
        uint64_t cur_cr3 = read_cr3();
        if (!vmm64_check_user_access((uint64_t*)cur_cr3, (uint64_t)req->buffer, total_buffer_bytes, false)) {
            return -14; /* -EFAULT */
        }
    }

    uint32_t fb_stride_dwords = g_fb_pitch / 4;
    uint32_t* fb_dest = g_fb_base + (req->y * fb_stride_dwords) + req->x;
    const uint8_t* src_bytes = (const uint8_t*)req->buffer;

    for (uint32_t r = 0; r < req->height; r++) {
        memcpy(fb_dest, src_bytes, row_bytes);
        fb_dest += fb_stride_dwords;
        src_bytes += src_pitch;
    }

    return 0;
}
