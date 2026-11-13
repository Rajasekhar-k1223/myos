#include "libelsea64.h"

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "shutdown") == 0) {
        println("[POWER-ACTION] Initiating system shutdown via sys_power_shutdown()...");
        int rc = sys_power_shutdown();
        printf("[POWER-ACTION] Shutdown returned %d\n", rc);
        return rc;
    } else if (argc > 1 && strcmp(argv[1], "reboot") == 0) {
        println("[POWER-ACTION] Initiating system reboot via sys_power_reboot()...");
        int rc = sys_power_reboot();
        printf("[POWER-ACTION] Reboot returned %d\n", rc);
        return rc;
    }
    println("Usage: test_power_action <shutdown|reboot>");
    return 1;
}
