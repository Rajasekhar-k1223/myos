# ELSEA OS – Sprint 6 Phase 0: Report 07
# Native Desktop Network Manager Design & LVGL v8 Integration

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**UI Framework:** Pure C with LVGL v8.3.11 (Native Desktop Compositor)  
**Strict Mandate:** ZERO REACT / ELECTRON / WEB RUNTIMES – 100% NATIVE CODE  

---

## 1. Executive Summary

This document specifies the design, user interface layout, event architecture, and kernel system call bindings for the **ELSEA OS Native Network Manager** (`netman64`).

The application is implemented as an integrated component of the Ring 3 desktop environment (`src/user64/gui/desktop64.c`), built entirely with standard LVGL v8.3.11 C widgets. It provides users with full visibility and control over network interfaces, DHCP leases, IP configurations, and real-time network diagnostics.

---

## 2. Window Architecture & Visual Layout

The Network Manager window (`s_win_netman`) is created via the existing window manager (`create_window("Network Manager", 200, 100, 680, 440)`).

```
+--------------------------------------------------------------------------+
| Network Manager                                                 [-]  [X] |
+--------------------------------------------------------------------------+
| [Status & Details] | [Configuration] | [Diagnostics] | [Connection Logs] |
+--------------------------------------------------------------------------+
| Interface: [ eth0 (Intel 82540EM Gigabit Ethernet)                   v ] |
| Link State: [ ● Connected (1000 Mbps Full-Duplex)                      ] |
| MAC Address:  52:54:00:12:34:56                                          |
|                                                                          |
| IP Address:   10.0.2.15                   Subnet Mask: 255.255.255.0     |
| Default GW:   10.0.2.2                    DNS Server:  10.0.2.3          |
| Mode:         DHCP (Dynamic Auto-Config)  Lease Left:  86400s            |
|                                                                          |
| Traffic Telemetry:                                                       |
|   RX Packets: 1,420 (1.2 MB)             TX Packets: 980 (480 KB)        |
|   RX Dropped: 0                          TX Errors:  0                   |
+--------------------------------------------------------------------------+
| [Refresh Status]                                     [Apply Config]      |
+--------------------------------------------------------------------------+
```

---

## 3. Detailed Tab Specifications

### Tab 1: Status & Details (`lv_tabview_add_tab`)
- **Device Dropdown (`lv_dropdown`):** Lists all enumerated Ethernet devices (`eth0`, `eth1`).
- **Connection Indicator:** Green/Red status badge displaying link speed (`1000 Mbps` or `Link Down`).
- **Hardware Metadata:** Displays hardware MAC address, active IP, Netmask, Gateway, and Primary DNS.
- **Real-Time Traffic Counters:** Dynamic labels showing RX/TX packet and byte counters updated periodically via a 1 Hz timer.

### Tab 2: Network Configuration
- **DHCP Toggle Switch (`lv_switch`):** Enables or disables automatic DHCP configuration.
- **Static Configuration Inputs (`lv_textarea`):**
  - IP Address (e.g. `192.168.1.100`)
  - Subnet Mask (e.g. `255.255.255.0`)
  - Default Gateway (e.g. `192.168.1.1`)
  - Preferred DNS (e.g. `8.8.8.8`)
- **Action Buttons:**
  - `[Apply Changes]`: Invokes `sys_net_config()` to update the kernel interface.
  - `[Renew DHCP Lease]`: Re-triggers DHCP DORA negotiation.

### Tab 3: Diagnostics & Ping Tool
- **Target Host Input (`lv_textarea`):** Input field for domain or IP (e.g. `10.0.2.2` or `google.com`).
- **Ping Button (`lv_btn`):** Dispatches ICMP echo requests through the socket layer.
- **Results Output Area (`lv_textarea`):** Displays round-trip times and packet loss statistics:
  ```text
  PING 10.0.2.2 (10.0.2.2): 56 data bytes
  64 bytes from 10.0.2.2: icmp_seq=1 ttl=64 time=0.82 ms
  64 bytes from 10.0.2.2: icmp_seq=2 ttl=64 time=0.74 ms
  --- 10.0.2.2 ping statistics ---
  2 packets transmitted, 2 received, 0% packet loss, rtt avg 0.78 ms
  ```

### Tab 4: Connection Event Log
- **Scrollable Event Log (`lv_textarea` with autoscroll):**
  Displays chronological kernel network events captured via `/dev/klog` or `sys_net_get_events()`:
  - `[INFO] eth0: Link is UP at 1000 Mbps`
  - `[INFO] eth0: DHCPDISCOVER transmitted`
  - `[INFO] eth0: DHCPOFFER received from 10.0.2.2`
  - `[INFO] eth0: Bound to 10.0.2.15/24`

---

## 4. Top System Panel Status Tray Integration

In `desktop64.c`, the top panel contains system status indicators. A native network status widget will be added to the right-hand status tray:

```c
static lv_obj_t* s_panel_net_icon = NULL;

void desktop_update_network_status(bool link_up, bool dhcp_bound) {
    if (!s_panel_net_icon) return;
    if (!link_up) {
        lv_label_set_text(s_panel_net_icon, "Ethernet: Disconnected");
        lv_obj_set_style_text_color(s_panel_net_icon, lv_palette_main(LV_PALETTE_RED), 0);
    } else if (dhcp_bound) {
        lv_label_set_text(s_panel_net_icon, "Ethernet: Connected");
        lv_obj_set_style_text_color(s_panel_net_icon, lv_palette_main(LV_PALETTE_GREEN), 0);
    } else {
        lv_label_set_text(s_panel_net_icon, "Ethernet: Acquiring IP...");
        lv_obj_set_style_text_color(s_panel_net_icon, lv_palette_main(LV_PALETTE_YELLOW), 0);
    }
}
```

Clicking the panel network indicator directly opens or focuses the Network Manager window (`s_win_netman`).

---

## 5. Kernel Syscall Integration Architecture

The userspace GUI communicates with the kernel network subsystem through two structured system calls:

1. **`sys_net_info(uint32_t dev_idx, elsea_net_info_t* out)` (Syscall 31):**
   Fills a userspace struct containing MAC, IP, Netmask, Gateway, DNS, link status, and packet statistics.
2. **`sys_net_config(uint32_t dev_idx, const elsea_net_config_t* in)` (Syscall 32):**
   Applies new IP parameters or triggers DHCP reconfiguration.
