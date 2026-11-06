# ELSEA OS – Known Limitations (RC-1)

---

### 1. Boot & Firmware Limitations
- **Legacy BIOS Only**: ELSEA OS RC-1 requires a legacy PC BIOS or UEFI with Compatibility Support Module (CSM) enabled. Direct UEFI 64-bit or 32-bit booting is not supported.
- **MBR Partition Limit**: Partition table creation is restricted to DOS MBR scheme (32-bit LBAs). Disks larger than 2.2 TB or disks requiring GPT partition schemes are rejected during preflight.

---

### 2. Filesystem Architecture
- **Dual Filesystem Structure**: The operating system boots with `initrd.tar` mounted as the initial root filesystem (`/`) in read-only RAM disk mode. The installed target partition is mounted at `/mnt/ext2` for persistent storage.
- **Root Pivot**: Full `pivot_root` into EXT2 is not implemented in RC-1.

---

### 3. Hardware Storage Constraints
- **Minimum Target Capacity**: A minimum of 256 MiB is enforced by preflight check 4 to prevent disk underflow. Disks under 256 MiB are rejected safely without destructive writes.
- **Single Primary Partition**: The automatic installer provisions 1 primary partition spanning the remaining disk space. Secondary and extended partition slicing is reserved for future releases.

---

### 4. Hardware Driver Scope
- **Graphics Acceleration**: The desktop relies on a high-performance linear framebuffer without hardware 2D/3D GPU acceleration.
- **Networking**: RTL8139 PCI driver supports IPv4 and basic raw sockets; wireless 802.11 is simulated/unsupported on bare metal.

