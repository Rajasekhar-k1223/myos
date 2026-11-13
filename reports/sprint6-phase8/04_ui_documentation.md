# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## UI Documentation & Desktop Integration

### 1. Graphical User Interface Overview
The Network Manager application is implemented as an interactive, dark-themed LVGL v8 component within `desktop64.c`.

![Network Manager Desktop](/home/ubuntu/myos/reports/sprint6-phase8/evidence/uefi_desktop_sprint6_p8.png)

### 2. Window Architecture & Capabilities
The Network Manager window (`w_netman`) features a 4-tab container:

1. **Dashboard Tab**:
   - Interface identification: Name (`eth0`) and Driver (`Intel 82540EM (e1000)`).
   - Hardware address: Formatted 48-bit MAC address (`52:54:00:12:34:56`).
   - Physical link state: Real-time status (`UP` / `DOWN`), negotiated speed (`1000 Mbps`), and duplex mode (`Full Duplex`).
   - IPv4 addressing: Current IPv4 address, Subnet Mask, Default Gateway, and primary/secondary DNS servers.
   - Operating Mode: Indicates whether configuration is managed dynamically by `DHCP` or statically assigned.
   - Traffic Telemetry: TX/RX packet counters, TX/RX byte counters, packet errors, and dropped frames.
   - Missing/unavailable fields are explicitly displayed as `Unknown` rather than fabricating placeholder data.

2. **Configuration Tab**:
   - Mode Toggle: Switch between automatic DHCP configuration and Static manual assignment.
   - IPv4 Fields: Input textareas for IP Address, Subnet Mask, Gateway, Primary DNS, and Secondary DNS.
   - Action Buttons:
     - `Apply`: Validates input format and applies configuration via `sys_net_set_config`.
     - `Save`: Persists configuration to `/etc/elsea/network.conf` using atomic write-and-rename.
     - `Revert`: Discards unsaved modifications and reloads current operational configuration.
   - Feedback Banner: Displays clear color-coded status messages (e.g. green for success, red for validation errors such as invalid IP or subnet mismatch).

3. **Diagnostics Tab**:
   - Gateway Ping: Invokes in-kernel ICMP Echo request to default gateway, reporting latency in milliseconds and packet loss.
   - DNS Lookup: Resolves hostnames (default `example.com`) against configured DNS servers with millisecond timing.
   - TCP Stream Reachability: Performs a lightweight socket connection check to verifying transport-layer connectivity.
   - UDP Echo Test: Sends datagrams to diagnostic echo endpoints to verify packet boundary preservation.

4. **Connection Monitor Tab**:
   - Real-time enumeration of kernel sockets.
   - Lists active endpoints: Protocol (`TCP` / `UDP`), State (`ESTABLISHED`, `LISTEN`, `CLOSE_WAIT`), Local IP:Port, Remote IP:Port, and Owning Process ID (`PID`).

### 3. Desktop Shell & Window Management Integration
- **App Launcher**: Expanded to 6 items:
  1. Terminal (`sh64.elf`)
  2. Files (`fileman`)
  3. Settings
  4. System Monitor
  5. Network Manager (`netman`)
  6. About ELSEA OS
- **Quick Dock**: Includes quick-launch icon for "Network".
- **Compositor Lifecycle**: Network Manager adheres to standard window controls (Focus, Minimize, Maximize, Close, Title bar drag).
- **Non-Blocking Background Refresh**: The desktop main loop polls network telemetry every 2000 ms using lightweight syscalls, ensuring fluid 60 FPS compositor responsiveness without frame stutter or input lag.
