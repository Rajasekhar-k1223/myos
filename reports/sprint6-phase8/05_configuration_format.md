# ELSEA OS – Sprint 6 Phase 8: Native Network Manager
## Configuration File Format & Persistence Specification

### 1. Specification & Path
- **Canonical Configuration File**: `/etc/elsea/network.conf`
- **Format**: Simple INI-style key-value text format, newline delimited (`\n`), ignoring whitespace and comments starting with `#`.
- **Version**: Explicitly versioned with `version=1` at header.

### 2. Format Schema
```ini
# ELSEA OS Network Configuration
version=1
interface=eth0
bootproto=dhcp       # Options: dhcp | static
ip=10.0.2.15         # Required if bootproto=static
netmask=255.255.255.0# Required if bootproto=static
gateway=10.0.2.2     # Optional
dns1=10.0.2.3        # Optional
dns2=8.8.8.8         # Optional
```

### 3. Atomic File Operations
To prevent file corruption during sudden system reboot, power outage, or concurrent processes:
1. `net_config_save_atomic(path, cfg)` creates a temporary file: `/etc/elsea/network.conf.tmp`.
2. Formats all configuration fields into the temporary file.
3. Performs a single atomic filesystem rename via `sys_rename("/etc/elsea/network.conf.tmp", "/etc/elsea/network.conf")` (or atomic copy and unlink where rename across boundaries is required).
4. Synchronizes filesystem dirty buffers to ensure disk persistence.

### 4. Corruption Recovery & Fallback
The configuration parser `net_config_restore_or_recover(path, cfg)` employs the following recovery strategy:
1. Validates that the file exists and is accessible.
2. Checks for `version=1`. If missing or invalid, or if syntax is corrupt, recovery is triggered.
3. Verifies that static IP and netmask adhere to standard IPv4 validation rules (`netif_validate_ipv4`).
4. If validation fails at any point:
   - Emits a diagnostic warning to the system console.
   - Falls back safely to dynamic DHCP mode on interface `eth0`.
   - Re-writes a clean, standard default configuration file to disk to self-heal the environment.
