# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## Architecture & Subsystem Design

```
+---------------------------------------------------------------------------------------+
|                                    RING 3 USER SPACE                                  |
|                                                                                       |
|   +-----------------------+     +-----------------------+     +-------------------+   |
|   |   desktop64.elf       |     |      netmgr.elf       |     |   test_netmgr64   |   |
|   |   LVGL Dark Dashboard |     |    CLI Diagnostic     |     |   Verification    |   |
|   |  (Status/Config/Diag) |     |  (Status/DHCP/Ping)   |     |   (22 Subtests)   |   |
|   +-----------+-----------+     +-----------+-----------+     +---------+---------+   |
|               |                             |                           |             |
|               +----------------------+      |      +--------------------+             |
|                                      |      |      |                                  |
|                                      v      v      v                                  |
|                               +----------------------------+                          |
|                               |      libelsea64.a          |                          |
|                               |  sys_net_* / net_config_*  |                          |
|                               +--------------+-------------+                          |
+----------------------------------------------|----------------------------------------+
|                                              |  Syscalls 39 - 46                      |
|                                              v                                        |
+---------------------------------------------------------------------------------------+
|                                    RING 0 KERNEL SPACE                                |
|                                                                                       |
|   +-------------------------------------------------------------------------------+   |
|   |                             syscall64.c Dispatcher                            |   |
|   |  - SYS_NET_INFO (39)       - SYS_NET_CONFIG (40)      - SYS_NET_PING (41)     |   |
|   |  - SYS_NET_DNS_LOOKUP (42) - SYS_NET_CONNS (43)       - SYS_NET_DHCP_RENEW(44)|   |
|   |  - SYS_SETUID (45)         - SYS_GETUID (46)                                  |   |
|   +---------------------------------------+---------------------------------------+   |
|                                           |                                           |
|       +-------------------+---------------+-------------------+                       |
|       |                   |                                   |                       |
|       v                   v                                   v                       |
|  +---------+     +--------------------+             +--------------------+            |
|  | netif64 |<--->| socket64.c & TCP   |             |  icmp64 & dns64    |            |
|  | Subsys  |     | Connection Tracker |             | Diagnostic Probes  |            |
|  +----+----+     +---------+----------+             +---------+----------+            |
|       |                    |                                  |                       |
|       +--------------------+----------------------------------+                       |
|                            |                                                          |
|                            v                                                          |
|                  +--------------------+                                               |
|                  |     net_device     |                                               |
|                  | (e1000 Driver NIC) |                                               |
|                  +--------------------+                                               |
+---------------------------------------------------------------------------------------+
```

### 1. Architectural Principles
1. **Separation of Concerns**: User-space GUI and CLI applications never manipulate hardware MMIO, DMA rings, or socket data structures directly. All requests pass through validated system calls.
2. **Zero In-Loop Deadlocks**: Lock-ordering hierarchy strictly enforces that subsystem spinlocks (`s_netif_lock`, `s_socket_lock`, `s_dns_lock`) are never held across external module calls that re-acquire internal locks.
3. **Atomic Configuration Transitions**: Network parameters (IP, mask, gateway, DNS) are checked against a comprehensive IPv4 validator before modification. Applying configuration happens under lock, and failures result in immediate rollback with `-EINVAL`.
4. **Non-Blocking UI Concurrency**: The LVGL desktop refresh mechanism queries kernel statistics at bounded intervals (2000 ms) in O(1) time without blocking window rendering, mouse event dispatch, or compositor frame presentation.
