#include "libelsea64.h"

int main(void) {
    println("[POWER-ACTION] Executing system reboot via sys_power_reboot()...");
    int rc = sys_power_reboot();
    printf("[POWER-ACTION] Reboot returned %d\n", rc);
    return rc;
}
