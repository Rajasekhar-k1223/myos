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
    sys_mkdir("/etc");
    sys_mkdir("/etc/elsea");

    /* Ensure desktop default config exists */
    stat_t cfg_st;
    if (sys_stat("/etc/elsea/desktop.conf", &cfg_st) != 0) {
        int cfg_fd = sys_create("/etc/elsea/desktop.conf", 0644);
        if (cfg_fd >= 0) {
            const char* default_cfg = "theme=dark\nresolution=1280x800\nscale=100\n";
            sys_write(cfg_fd, default_cfg, strlen(default_cfg));
            sys_close(cfg_fd);
            printf("[INIT64] Created default /etc/elsea/desktop.conf\n");
        }
    }

    /* Ensure default network configuration exists */
    stat_t net_st;
    if (sys_stat("/etc/elsea/network.conf", &net_st) != 0) {
        net_config_t default_net;
        memset(&default_net, 0, sizeof(default_net));
        strncpy(default_net.name, "eth0", sizeof(default_net.name) - 1);
        default_net.use_dhcp = true;
        net_config_save_atomic("/etc/elsea/network.conf", &default_net);
        printf("[INIT64] Created default /etc/elsea/network.conf (DHCP mode)\n");
    }

    /* Create marker file for persistence verification across cold boots */
    const char* marker_path = "/var/userspace_marker.txt";
    const char* marker_content = "ELSEA_OS_X86_64_USERSPACE_PERSISTENCE_CONFIRMED\nPID1_ACTIVE=TRUE\nDESKTOP_ACTIVE=TRUE\n";
    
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

    /* Run Graphics Service Security Audit in Ring 3 */
    printf("[INIT64] Launching Graphics Service Security Audit (/bin/test_gfx_sec64.elf)...\n");
    int sec_pid = sys_exec("/bin/test_gfx_sec64.elf");
    if (sec_pid > 0) {
        int sec_status = 0;
        while (sys_wait(sec_pid, &sec_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Graphics Service Security Audit finished with exit code %d\n", sec_status);
    }

    /* Run Socket Subsystem User-Space Test Suite in Ring 3 */
    printf("[INIT64] Launching User-Space Socket Verification (/bin/test_socket64.elf)...\n");
    int sock_pid = sys_exec("/bin/test_socket64.elf");
    if (sock_pid > 0) {
        int sock_status = 0;
        while (sys_wait(sock_pid, &sock_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] User-Space Socket Verification finished with exit code %d\n", sock_status);
    }

    /* Run Network Manager User-Space Test Suite in Ring 3 */
    printf("[INIT64] Launching Network Manager Verification (/bin/test_netmgr64.elf)...\n");
    int netmgr_pid = sys_exec("/bin/test_netmgr64.elf");
    if (netmgr_pid > 0) {
        int netmgr_status = 0;
        while (sys_wait(netmgr_pid, &netmgr_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Network Manager Verification finished with exit code %d\n", netmgr_status);
    }

    /* Run Network Security Verification in Ring 3 */
    printf("[INIT64] Launching Network Security Verification (/bin/test_security64.elf)...\n");
    int sec_net_pid = sys_exec("/bin/test_security64.elf");
    if (sec_net_pid > 0) {
        int sec_net_status = 0;
        while (sys_wait(sec_net_pid, &sec_net_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Network Security Verification finished with exit code %d\n", sec_net_status);
    }

    /* Run End-to-End Application Network Verification in Ring 3 */
    printf("[INIT64] Launching End-to-End Network Verification (/bin/test_e2e_net64.elf)...\n");
    int e2e_pid = sys_exec("/bin/test_e2e_net64.elf");
    if (e2e_pid > 0) {
        int e2e_status = 0;
        while (sys_wait(e2e_pid, &e2e_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] End-to-End Network Verification finished with exit code %d\n", e2e_status);
    }

    /* Run Device Manager User-Space Test Suite in Ring 3 */
    printf("[INIT64] Launching Device Manager Verification (/bin/test_devmgr64.elf)...\n");
    int devmgr_pid = sys_exec("/bin/test_devmgr64.elf");
    if (devmgr_pid > 0) {
        int devmgr_status = 0;
        while (sys_wait(devmgr_pid, &devmgr_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Device Manager Verification finished with exit code %d\n", devmgr_status);
    }

    /* Run Power Management User-Space Test Suite in Ring 3 (Sprint 7 Phase 2) */
    printf("[INIT64] Launching Power Management Verification (/bin/test_power64.elf)...\n");
    int power_pid = sys_exec("/bin/test_power64.elf");
    if (power_pid > 0) {
        int power_status = 0;
        while (sys_wait(power_pid, &power_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Power Management Verification finished with exit code %d\n", power_status);
    }

    /* Run Diagnostic Shell in Ring 3 */
    printf("[INIT64] Launching Diagnostic Shell (/bin/sh64.elf)...\n");
    int sh_pid = sys_exec("/bin/sh64.elf");
    if (sh_pid > 0) {
        int sh_status = 0;
        while (sys_wait(sh_pid, &sh_status) == -11) {
            sys_sleep(50);
        }
        printf("[INIT64] Diagnostic Shell finished with exit code %d\n", sh_status);
    }

    /* Check for automated power action trigger (Sprint 7 Phase 2) */
    int pwr_cmd_fd = sys_open("/etc/power_test.cmd", 0);
    if (pwr_cmd_fd >= 0) {
        char cmd_buf[32];
        memset(cmd_buf, 0, sizeof(cmd_buf));
        int64_t n = sys_read(pwr_cmd_fd, cmd_buf, sizeof(cmd_buf) - 1);
        sys_close(pwr_cmd_fd);
        sys_unlink("/etc/power_test.cmd");
        if (n > 0) {
            if (strncmp(cmd_buf, "shutdown", 8) == 0) {
                printf("[INIT64] Automated test trigger: SHUTDOWN (/bin/test_shutdown.elf)\n");
                sys_exec("/bin/test_shutdown.elf");
                for (int i = 0; i < 50; i++) sys_sleep(100);
            } else if (strncmp(cmd_buf, "reboot", 6) == 0) {
                printf("[INIT64] Automated test trigger: REBOOT (/bin/test_reboot.elf)\n");
                sys_exec("/bin/test_reboot.elf");
                for (int i = 0; i < 50; i++) sys_sleep(100);
            }
        }
    }

    /* Spawn native graphical desktop */
    printf("[INIT64] Spawning native graphical desktop (/bin/desktop64.elf)...\n");
    int desktop_pid = sys_exec("/bin/desktop64.elf");
    if (desktop_pid > 0) {
        printf("[INIT64] Graphical desktop launched successfully with PID %d\n", desktop_pid);
    } else {
        printf("[INIT64] Warning: Failed to launch /bin/desktop64.elf (code %d), falling back to shell...\n", desktop_pid);
        int shell_pid = sys_exec("/bin/sh64.elf");
        if (shell_pid > 0) {
            printf("[INIT64] Diagnostic shell launched with PID %d\n", shell_pid);
        }
    }

    /* PID 1 child reaper & supervision loop */
    int desktop_crashes = 0;
    while (1) {
        int status = 0;
        int dead_pid = sys_wait(-1, &status);
        if (dead_pid > 0) {
            printf("[INIT64] Reaped terminated child process PID %d with exit code %d\n", dead_pid, status);
            if (dead_pid == desktop_pid) {
                desktop_crashes++;
                if (desktop_crashes <= 3) {
                    printf("[INIT64] Desktop process terminated (code %d). Restarting desktop (attempt %d/3)...\n",
                           status, desktop_crashes);
                    sys_sleep(1000);
                    desktop_pid = sys_exec("/bin/desktop64.elf");
                    if (desktop_pid > 0) {
                        printf("[INIT64] Desktop successfully restarted with PID %d\n", desktop_pid);
                    }
                } else {
                    printf("[INIT64] Desktop crash limit reached (%d failures). Spawning emergency diagnostic shell (/bin/sh64.elf)...\n",
                           desktop_crashes);
                    int shell_pid = sys_exec("/bin/sh64.elf");
                    if (shell_pid > 0) {
                        printf("[INIT64] Diagnostic rescue shell running as PID %d\n", shell_pid);
                    }
                    desktop_pid = -1;
                }
            }
        }
        sys_sleep(500);
    }

    return 0;
}

