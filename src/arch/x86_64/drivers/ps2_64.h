#ifndef ELSEA_X86_64_PS2_64_H
#define ELSEA_X86_64_PS2_64_H

#include <stdint.h>
#include <stdbool.h>

#define EVENT_TYPE_KEY_DOWN      1
#define EVENT_TYPE_KEY_UP        2
#define EVENT_TYPE_MOUSE_MOVE    3
#define EVENT_TYPE_MOUSE_BUTTON  4

typedef struct {
    uint32_t type;
    uint32_t code;      /* Keycode or button mask (1=L, 2=R, 4=M) */
    int32_t  param1;    /* Mouse X or character */
    int32_t  param2;    /* Mouse Y */
} elsea_input_event_t;

void ps2_64_init(uint32_t screen_width, uint32_t screen_height);
void kbd64_irq_handler(void);
void mouse64_irq_handler(void);
bool ps2_64_pop_event(elsea_input_event_t* out_ev);
void ps2_64_push_event(const elsea_input_event_t* ev);
void ps2_64_get_mouse_state(int32_t* out_x, int32_t* out_y, uint8_t* out_btns);

#endif /* ELSEA_X86_64_PS2_64_H */

