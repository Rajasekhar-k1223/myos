#include "ps2_64.h"
#include "../input/input64.h"
#include "../cpu/cpu64.h"
#include "../interrupts/apic64.h"
#include "serial64.h"
#include <string.h>

#define PS2_DATA_PORT    0x60
#define PS2_STATUS_PORT  0x64
#define PS2_COMMAND_PORT 0x64

#define EVENT_QUEUE_SIZE 256
static elsea_input_event_t s_event_queue[EVENT_QUEUE_SIZE];
static volatile int s_event_head = 0;
static volatile int s_event_tail = 0;

static uint32_t s_screen_w = 1280;
static uint32_t s_screen_h = 800;

static volatile int32_t s_mouse_x = 640;
static volatile int32_t s_mouse_y = 400;
static volatile uint8_t s_mouse_buttons = 0;
static uint8_t s_mouse_cycle = 0;
static uint8_t s_mouse_bytes[3];

static int s_shift_held = 0;
static int s_ctrl_held = 0;
static int s_alt_held = 0;

/* Standard US Scancode Set 1 -> ASCII */
static const char sc_ascii[128] = {
      0,  27, '1', '2', '3', '4', '5', '6', '7', '8',
    '9', '0', '-', '=', '\b', '\t',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p',
    '[', ']', '\n',  0, 'a', 's', 'd', 'f', 'g', 'h',
    'j', 'k', 'l', ';','\'', '`',   0,'\\', 'z', 'x',
    'c', 'v', 'b', 'n', 'm', ',', '.', '/',   0, '*',
      0, ' '
};

static const char sc_ascii_shift[128] = {
      0,  27, '!', '@', '#', '$', '%', '^', '&', '*',
    '(', ')', '_', '+', '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P',
    '{', '}', '\n',  0, 'A', 'S', 'D', 'F', 'G', 'H',
    'J', 'K', 'L', ':', '"', '~',   0, '|', 'Z', 'X',
    'C', 'V', 'B', 'N', 'M', '<', '>', '?',   0, '*',
      0, ' '
};

void ps2_64_push_event(const elsea_input_event_t* ev) {
    if (!ev) return;
    int next = (s_event_head + 1) % EVENT_QUEUE_SIZE;
    if (next != s_event_tail) {
        s_event_queue[s_event_head] = *ev;
        s_event_head = next;
    }

    /* Also forward into unified input64 subsystem */
    input_event_t iev = {0};
    iev.timestamp = 0;
    iev.device_id = 0;
    if (ev->type == EVENT_TYPE_KEY_DOWN) {
        iev.type = INPUT_EVENT_KEY_DOWN;
        iev.code = ev->param1 ? ev->param1 : (int32_t)ev->code;
        iev.value_x = (int32_t)ev->code;
        iev.value_y = ev->param1;
    } else if (ev->type == EVENT_TYPE_KEY_UP) {
        iev.type = INPUT_EVENT_KEY_UP;
        iev.code = ev->param1 ? ev->param1 : (int32_t)ev->code;
        iev.value_x = (int32_t)ev->code;
        iev.value_y = ev->param1;
    } else if (ev->type == EVENT_TYPE_MOUSE_MOVE) {
        iev.type = INPUT_EVENT_MOUSE_MOVE;
        iev.code = (int32_t)ev->code;
        iev.value_x = ev->param1;
        iev.value_y = ev->param2;
    } else if (ev->type == EVENT_TYPE_MOUSE_BUTTON) {
        iev.type = INPUT_EVENT_MOUSE_BUTTON_DOWN;
        iev.code = (int32_t)ev->code;
        iev.value_x = ev->param1;
        iev.value_y = ev->param2;
    }
    if (iev.type != 0) {
        input64_push_event(&iev);
    }
}

bool ps2_64_pop_event(elsea_input_event_t* out_ev) {
    if (!out_ev || s_event_head == s_event_tail) return false;
    *out_ev = s_event_queue[s_event_tail];
    s_event_tail = (s_event_tail + 1) % EVENT_QUEUE_SIZE;
    return true;
}

void ps2_64_get_mouse_state(int32_t* out_x, int32_t* out_y, uint8_t* out_btns) {
    if (out_x) *out_x = s_mouse_x;
    if (out_y) *out_y = s_mouse_y;
    if (out_btns) *out_btns = s_mouse_buttons;
}

static inline void ps2_wait_write(void) {
    for (int timeout = 0; timeout < 100000; timeout++) {
        if ((inb(PS2_STATUS_PORT) & 0x02) == 0) return;
    }
}

static inline void ps2_wait_read(void) {
    for (int timeout = 0; timeout < 100000; timeout++) {
        if (inb(PS2_STATUS_PORT) & 0x01) return;
    }
}

static void mouse_write(uint8_t val) {
    ps2_wait_write();
    outb(PS2_COMMAND_PORT, 0xD4);
    ps2_wait_write();
    outb(PS2_DATA_PORT, val);
}

static uint8_t mouse_read(void) {
    ps2_wait_read();
    return inb(PS2_DATA_PORT);
}

void ps2_64_init(uint32_t screen_width, uint32_t screen_height) {
    s_screen_w = screen_width ? screen_width : 1280;
    s_screen_h = screen_height ? screen_height : 800;
    s_mouse_x = (int32_t)(s_screen_w / 2);
    s_mouse_y = (int32_t)(s_screen_h / 2);
    s_mouse_buttons = 0;
    s_mouse_cycle = 0;

    /* 1. Enable auxiliary mouse device on PS/2 controller */
    ps2_wait_write();
    outb(PS2_COMMAND_PORT, 0xA8);

    /* 2. Read Controller Configuration Byte */
    ps2_wait_write();
    outb(PS2_COMMAND_PORT, 0x20);
    ps2_wait_read();
    uint8_t status = inb(PS2_DATA_PORT);

    /* Enable IRQ 1 (keyboard) and IRQ 12 (mouse), enable mouse clock */
    status |= 0x03;   /* Bit 0=Kbd IRQ, Bit 1=Mouse IRQ */
    status &= ~0x20;  /* Bit 5=Mouse clock disable (clear to enable) */

    ps2_wait_write();
    outb(PS2_COMMAND_PORT, 0x60);
    ps2_wait_write();
    outb(PS2_DATA_PORT, status);

    /* 3. Set default mouse configuration */
    mouse_write(0xF6);
    (void)mouse_read(); /* Discard ACK */

    /* 4. Enable mouse packet streaming */
    mouse_write(0xF4);
    (void)mouse_read(); /* Discard ACK */

    /* 5. Unmask IRQs: on legacy PIC only if APIC is inactive */
    if (!apic64_is_active()) {
        uint8_t pic1 = inb(0x21);
        outb(0x21, pic1 & ~0x06); /* Clear bits 1 and 2 */
        io_wait();

        uint8_t pic2 = inb(0xA1);
        outb(0xA1, pic2 & ~0x10); /* Clear bit 4 */
        io_wait();
    } else {
        serial64_print("[PS2_64] APIC active: interrupts routed through IOAPIC (PIC remains masked).\n");
    }

    serial64_printf("[PS2_64] PS/2 Keyboard (IRQ 1) and Mouse (IRQ 12) initialized (%dx%d).\n",
                    s_screen_w, s_screen_h);
}

void kbd64_irq_handler(void) {
    uint8_t sc = inb(PS2_DATA_PORT);

    if (sc == 0x2A || sc == 0x36) { s_shift_held = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { s_shift_held = 0; return; }
    if (sc == 0x1D) { s_ctrl_held = 1; return; }
    if (sc == 0x9D) { s_ctrl_held = 0; return; }
    if (sc == 0x38) { s_alt_held = 1; return; }
    if (sc == 0xB8) { s_alt_held = 0; return; }

    bool is_release = (sc & 0x80) != 0;
    uint8_t base_sc = sc & 0x7F;

    elsea_input_event_t ev;
    ev.type = is_release ? EVENT_TYPE_KEY_UP : EVENT_TYPE_KEY_DOWN;
    ev.code = base_sc;
    ev.param1 = 0;
    ev.param2 = 0;

    if (base_sc < sizeof(sc_ascii)) {
        char ch = s_shift_held ? sc_ascii_shift[base_sc] : sc_ascii[base_sc];
        ev.param1 = (int32_t)(uint8_t)ch;
    }

    ps2_64_push_event(&ev);
}

void mouse64_irq_handler(void) {
    uint8_t b = inb(PS2_DATA_PORT);

    switch (s_mouse_cycle) {
        case 0:
            /* Bit 3 must be 1 for valid packet sync in standard PS/2 */
            if ((b & 0x08) == 0) {
                s_mouse_cycle = 0;
                return;
            }
            s_mouse_bytes[0] = b;
            s_mouse_cycle = 1;
            break;

        case 1:
            s_mouse_bytes[1] = b;
            s_mouse_cycle = 2;
            break;

        case 2: {
            s_mouse_bytes[2] = b;
            s_mouse_cycle = 0;

            uint8_t flags = s_mouse_bytes[0];
            int32_t dx = (int32_t)s_mouse_bytes[1];
            int32_t dy = (int32_t)s_mouse_bytes[2];

            /* Sign extension */
            if (flags & 0x10) dx |= 0xFFFFFF00;
            if (flags & 0x20) dy |= 0xFFFFFF00;

            /* Ignore overflow bytes */
            if (flags & 0xC0) return;

            s_mouse_x += dx;
            s_mouse_y -= dy; /* PS/2 Y is inverted */

            /* Clamp to screen bounds */
            if (s_mouse_x < 0) s_mouse_x = 0;
            if (s_mouse_y < 0) s_mouse_y = 0;
            if (s_mouse_x >= (int32_t)s_screen_w) s_mouse_x = (int32_t)s_screen_w - 1;
            if (s_mouse_y >= (int32_t)s_screen_h) s_mouse_y = (int32_t)s_screen_h - 1;

            uint8_t new_buttons = flags & 0x07; /* Bit 0=Left, Bit 1=Right, Bit 2=Middle */

            elsea_input_event_t ev;
            if (new_buttons != s_mouse_buttons) {
                ev.type = EVENT_TYPE_MOUSE_BUTTON;
                ev.code = new_buttons;
                ev.param1 = s_mouse_x;
                ev.param2 = s_mouse_y;
                ps2_64_push_event(&ev);
                s_mouse_buttons = new_buttons;
            } else if (dx != 0 || dy != 0) {
                ev.type = EVENT_TYPE_MOUSE_MOVE;
                ev.code = s_mouse_buttons;
                ev.param1 = s_mouse_x;
                ev.param2 = s_mouse_y;
                ps2_64_push_event(&ev);
            }
            break;
        }
    }
}

