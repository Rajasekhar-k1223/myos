#include "libelsea64.h"

int main(void) {
    println("[POWER-ACTION] Executing system shutdown via sys_power_shutdown()...");
    int rc = sys_power_shutdown();
    printf("[POWER-ACTION] Shutdown returned %d\n", rc);
    return rc;
}
