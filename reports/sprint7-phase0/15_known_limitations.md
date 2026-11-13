# ELSEA OS – Sprint 7 Phase 0: Known Platform Limitations

## 1. Scope & Architectural Boundaries

This report documents the architectural, security, and hardware boundaries of the ELSEA OS platform entering Sprint 7:

### A. Power & ACPI Boundaries
1. **No General AML Interpreter**: The kernel does not incorporate ACPICA or a full general-purpose AML stack machine. Dynamic ACPI features requiring runtime method evaluation (such as battery percentage `_BST`, ACPI thermal active cooling `_ACx`, or docking station hotplug) are not supported.
2. **S3 Sleep / Suspend Infeasible**: S3 state requires real-mode waking vectors and full driver device power management (D0 -> D3 transitions) across NVMe, xHCI, and e1000. S3 remains strictly out of scope.

### B. Multi-Core (SMP) Boundaries
1. **Single-Core Default**: Until Phase 5 and 6 are completed and certified, the kernel runs strictly in uniprocessor mode (BSP only).
2. **No CPU Hotplug**: Dynamically adding or removing CPU sockets at runtime is not supported.
3. **No NUMA Balancing**: Memory allocations treat all RAM as Uniform Memory Access (UMA).

### C. Input & Peripheral Boundaries
1. **Trackpad Multi-Touch Gestures**: Basic single-finger point and click can be supported, but complex 3-finger and 4-finger window manager gestures require extensive gesture recognition engines beyond the scope of a core kernel input layer.
2. **Bluetooth Audio / Input**: Bluetooth HCI transport (ACL/SCO/L2CAP/A2DP) is not implemented in the 64-bit kernel. All audio and input devices must be physically connected via PCI, USB, or I²C.

### D. Graphics & Display Boundaries
1. **Fixed Boot Resolution**: Screen resolution is determined by the UEFI firmware GOP mode at boot time. No dynamic modesetting (KMS) or resolution switching is supported.
2. **Software CPU Blitting**: All 2D window rendering and desktop composition rely on CPU software blitting to linear VRAM. Hardware 3D acceleration (Vulkan, OpenGL, DRI) is out of scope.
3. **Single Display Surface**: Multi-monitor desktop spanning and external video output hotplugging are not supported.

### E. Storage & Networking Boundaries
1. **Single Active NIC**: The network stack binds to `eth0` (Intel 82540EM). Multi-NIC link aggregation, bonding, and bridging are not supported.
2. **No Wi-Fi (802.11)**: Wireless networking, WPA2/WPA3 handshakes, and Wi-Fi drivers are out of scope.
3. **IPv4 Only**: The network stack does not process IPv6 frames.

### F. Security & Entropy Boundaries
1. **Software Entropy Fallback**: When running on virtualized or older CPUs lacking `RDRAND`/`RDSEED`, the CSPRNG falls back to cycle counter jitter (`rdtsc`), which is not cryptographically unguessable.
2. **Production Security Blocked**: Production security status remains **`BLOCKED`** until tested on physical hardware with verified TRNG silicon.
3. **Direct Physical DMA (No IOMMU)**: Bus master devices execute untranslated DMA to host physical frames.
