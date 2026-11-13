# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## Files Created & Modified

### 1. Created Files
| File Path | Description | Lines of Code |
| :--- | :--- | :---: |
| `src/user64/test_netmgr64.c` | User-space automated verification suite with 22 subtests | 242 |
| `src/user64/netmgr.c` | Standalone CLI utility (`status`, `dhcp`, `ping`, `dns`, `conns`, `save`, `restore`) | 196 |
| `test_sprint6_phase8_network_manager.py` | Complete test harness with 35-item certification matrix | 478 |
| `reports/sprint6-phase8/` | Comprehensive technical certification reports & evidence | -- |

### 2. Modified Files
| File Path | Scope of Modification |
| :--- | :--- |
| `src/arch/x86_64/net/net_device.h` | Appended driver metadata fields (`driver_name`, `speed_mbps`, `full_duplex`) at end of struct to preserve offset stability |
| `src/arch/x86_64/drivers/net/e1000_64.c` | Initialized driver metadata (`"Intel 82540EM (e1000)"`, 1000 Mbps, Full Duplex) |
| `src/arch/x86_64/net/netif64.h` | Declared `netif_apply_static`, `netif_validate_ipv4`, `netif_set_dns`, `netif_set_link`, `netif_renew_dhcp` |
| `src/arch/x86_64/net/netif64.c` | Implemented input validation, atomic static configuration, lock hierarchy adherence, link state setting, and DHCP renewal |
| `src/arch/x86_64/net/socket64.h` | Defined `net_conn_info_t` structure; declared `socket64_get_connections` |
| `src/arch/x86_64/net/socket64.c` | Implemented connection enumeration across active TCP/UDP endpoints under spinlock |
| `src/arch/x86_64/kernel/process64.h` | Added `uid` and `gid` security fields to `process64_t`; declared `process64_setuid` / `process64_getuid` |
| `src/arch/x86_64/kernel/process64.c` | Initialized process credentials; implemented UID manipulation functions |
| `src/arch/x86_64/kernel/syscall64.h` | Defined syscall numbers 39..46 and parameter structures (`net_info_t`, `net_config_t`, `net_ping_req_t`, `net_dns_req_t`) |
| `src/arch/x86_64/kernel/syscall64.c` | Implemented syscall handlers 39..46 with root privilege checking (`cur->uid == 0`) and user-pointer verification |
| `src/user64/libelsea64.h` | Added user-space syscall declarations and `/etc/elsea/network.conf` helper prototypes |
| `src/user64/libelsea64.c` | Implemented `sys_net_*` syscall wrappers, file parser `net_config_load`, atomic writer `net_config_save_atomic`, and fallback loader |
| `src/user64/gui/desktop64.c` | Integrated Network Manager LVGL window (Dashboard, Config, Diag, Conns), added to launcher (6 apps) & dock, added periodic refresh |
| `src/user64/init64.c` | Created `/etc/elsea/network.conf` default init; executed `test_netmgr64.elf` before desktop |
| `src/user64/sh64.c` | Added `netmgr` builtin diagnostic command |
| `Makefile` | Added compilation rules for `test_netmgr64.elf` and `netmgr.elf`; bundled into `initrd64.tar` and `uefi_disk.img` |
| `test_sprint6_phase7_sockets.py` | Updated regression checks to accommodate 6 desktop applications and 15 shell diagnostic commands |
