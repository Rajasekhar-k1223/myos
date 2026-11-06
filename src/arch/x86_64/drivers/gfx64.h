#ifndef ELSEA_X86_64_GFX64_H
#define ELSEA_X86_64_GFX64_H

#include <stdint.h>
#include <stdbool.h>
#include "shared/boot_info.h"

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
    uint32_t format; /* 0 = ARGB8888 */
} elsea_gfx_info_t;

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    const void* buffer;
} elsea_gfx_present_t;

void gfx64_init(const elsea_uefi_boot_info_t* bi);
void gfx64_get_info(elsea_gfx_info_t* out_info);
int gfx64_present(const elsea_gfx_present_t* req, bool is_user_call);

#endif /* ELSEA_X86_64_GFX64_H */

