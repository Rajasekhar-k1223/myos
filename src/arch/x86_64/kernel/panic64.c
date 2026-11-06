#include "panic64.h"
#include "../drivers/serial64.h"
#include "../drivers/fbconsole64.h"

void kpanic64(const char* message, const char* file, int line) {
    /* Disable interrupts */
    __asm__ volatile ("cli");

    serial64_print("\n\n=======================================================\n");
    serial64_printf("                  *** KERNEL PANIC ***                  \n");
    serial64_print("=======================================================\n");
    serial64_printf("Panic Message: %s\n", message ? message : "(unspecified)");
    serial64_printf("Location:      %s:%d\n", file ? file : "unknown", line);
    serial64_print("System halted to prevent data corruption.\n");
    serial64_print("=======================================================\n");

    /* Render panic box on framebuffer console */
    fbconsole64_set_color(0x00EF4444, 0x000F172A); /* Red on Navy */
    fbconsole64_printf("\n\n*** KERNEL PANIC ***\n");
    fbconsole64_printf("Message: %s\n", message ? message : "(unspecified)");
    fbconsole64_printf("At:      %s:%d\n", file ? file : "unknown", line);
    fbconsole64_printf("System Halted.\n");

    while (1) {
        __asm__ volatile ("hlt");
    }
}

