#include "libelsea64.h"

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    println("\n========================================================");
    println("      ELSEA OS 1.0.4 (x86_64 UEFI) - System Init (PID 1) ");
    println("========================================================");

    uint32_t pid = sys_getpid();
    uint32_t ppid = sys_getppid();
    uint64_t uptime = sys_uptime();

    printf("[INIT64] Running as PID: %d, PPID: %d, Uptime: %d ms\n", pid, ppid, (uint32_t)uptime);
    printf("[INIT64] Ring 3 User Mode execution successfully established!\n");

    /* Create system directories if they don't exist */
    sys_mkdir("/var");
    sys_mkdir("/tmp");

    /* Create marker file for persistence verification across cold boots */
    const char* marker_path = "/var/userspace_marker.txt";
    const char* marker_content = "ELSEA_OS_X86_64_USERSPACE_PERSISTENCE_CONFIRMED\nPID1_ACTIVE=TRUE\n";
    
    int fd = sys_create(marker_path, 0644);
    if (fd < 0) {
        /* If already exists or error, try open */
        fd = sys_open(marker_path, 0);
    }
    if (fd >= 0) {
        sys_write(fd, marker_content, strlen(marker_content));
        sys_close(fd);
        printf("[INIT64] Written persistence marker to %s\n", marker_path);
    }

    stat_t st;
    if (sys_stat(marker_path, &st) == 0) {
        printf("[INIT64] Verified marker stat: size=%d bytes, inode=%d\n", st.size, st.inode);
    }

    /* Spawn userspace diagnostic shell */
    printf("[INIT64] Spawning diagnostic shell (/bin/sh64.elf)...\n");
    int shell_pid = sys_exec("/bin/sh64.elf");
    if (shell_pid > 0) {
        printf("[INIT64] Shell launched successfully with PID %d\n", shell_pid);
    } else {
        printf("[INIT64] Failed to launch /bin/sh64.elf (code %d)\n", shell_pid);
    }

    /* PID 1 child reaper loop */
    while (1) {
        int status = 0;
        int dead_pid = sys_wait(-1, &status);
        if (dead_pid > 0) {
            printf("[INIT64] Reaped terminated child process PID %d with exit code %d\n", dead_pid, status);
        }
        sys_sleep(500);
    }

    return 0;
}

