# ELSEA OS Sprint 5 Phase 5: Unified Kernel Input-Event Subsystem

## 1. Subsystem Architecture and Purpose

The Unified Kernel Input-Event Subsystem (`src/arch/x86_64/input/input64.c` and `input64.h`) decouples physical input hardware controllers from userspace applications and graphical desktop environments.

Historically, operating systems frequently suffer from driver tight-coupling, where mouse or keyboard drivers directly invoke window manager routines or access display hardware. ELSEA OS enforces strict architectural separation:
1. **Device Independence**: Hardware drivers (USB HID Keyboard, USB HID Mouse, PS/2 Keyboard, PS/2 Mouse, and future I2C HID touchpads) translate raw hardware signals into a single standardized kernel event format.
2. **Bounded Buffer Isolation**: Drivers push events into a pre-allocated 256-entry circular queue with overflow accounting and zero heap allocations.
3. **Userspace Decoupling**: Applications (such as PID 3 `desktop64.elf`) retrieve events via a non-blocking system call (`SYS_GET_EVENT`, syscall 23), ensuring that high-load graphics rendering never blocks input capture.

---

## 2. Event Representation

```c
typedef enum {
    INPUT_EVENT_KEY_DOWN = 1,
    INPUT_EVENT_KEY_UP = 2,
    INPUT_EVENT_MOUSE_MOVE = 3,
    INPUT_EVENT_MOUSE_BUTTON_DOWN = 4,
    INPUT_EVENT_MOUSE_BUTTON_UP = 5,
    INPUT_EVENT_MOUSE_WHEEL = 6
} input_event_type_t;

typedef struct {
    uint64_t           timestamp;
    uint32_t           device_id;
    input_event_type_t type;
    int32_t            code;      /* Keycode or ASCII character */
    int32_t            value_x;   /* Mouse absolute/relative X */
    int32_t            value_y;   /* Mouse absolute/relative Y */
    uint32_t           modifiers; /* Bitmask of INPUT_MOD_* */
} input_event_t;
```

---

## 3. Coexistence and Backward Compatibility with Legacy PS/2

To maintain 100% backward compatibility with Sprint 4 userspace binaries (`test_gfx_sec64.elf` and existing desktop builds), `input64` provides dual extraction functions:

```c
bool input64_pop_event(input_event_t* out_ev);
bool input64_pop_legacy(elsea_input_event_t* out_ev);
```

- When `sys_get_event` is called from userspace, `input64_pop_legacy` maps the internal event into the 16-byte `elsea_input_event_t` structure.
- Legacy PS/2 input drivers in `ps2_64.c` push into `input64` simultaneously with USB HID drivers.
- As a result, both USB keyboards/mice and PS/2 keyboards/mice feed the desktop cooperatively without device contention or dropped keystrokes.

---

## 4. Diagnostics and Telemetry

The subsystem maintains precise runtime metrics:
- Total events processed
- Queue overflows and dropped events
- Event tallies categorized by type (Key Down, Key Up, Mouse Move, Mouse Button, Mouse Wheel)
- Current virtual pointer coordinates and button mask.
