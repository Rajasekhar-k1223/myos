#include "lvgl.h"
#include "tar.h"
#include "src/extra/libs/tiny_ttf/lv_tiny_ttf.h"

void test_ttf(void) {
    size_t size;
    void* data = tar_get_file("font.ttf", &size);
    terminal_printf("font.ttf data=%p size=%d\n", data, size);
    if (data) {
        lv_font_t* f = lv_tiny_ttf_create_data(data, size, 16);
        terminal_printf("tiny_ttf_create=%p\n", f);
    }
}
