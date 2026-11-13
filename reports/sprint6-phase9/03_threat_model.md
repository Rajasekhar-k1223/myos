# ELSEA OS – Sprint 6 Phase 9: Network Security & Reliability Certification
## Document 03: Threat Model & Security Boundaries

### 1. Attacker Profiles & Trust Boundaries
ELSEA OS models three primary threat vectors operating across network and operating system boundaries:

```
+---------------------------------------------------------------------------------+
|                                 THREAT ACTORS                                   |
|                                                                                 |
|  [Off-Path Remote Attacker]      [Local Network Attacker]    [Unprivileged Ring 3]
|     - Internet/WAN                 - Same LAN segment           - Local Process  |
|     - Blind packet injection       - ARP spoofing / MitM        - Syscall fuzzing|
|     - TCP SYN/RST spoofing         - DHCP rogue server          - Privilege esc  |
|     - DNS cache poisoning          - Packet sniffing            - Kernel memory  |
+-------------------+----------------------+--------------------+-----------------+
                    |                      |                    |
                    v                      v                    v
+---------------------------------------------------------------------------------+
|                                 ELSEA OS KERNEL                                 |
|                                                                                 |
|   +-------------------+    +----------------------+    +--------------------+   |
|   | e1000 Driver NIC  |    | Protocol Validation  |    | Syscall Guard      |   |
|   | DMA boundary      |    | Checksums, bounds    |    | User copy, UID 0   |   |
|   +-------------------+    +----------------------+    +--------------------+   |
|                                                                                 |
|   +-------------------------------------------------------------------------+   |
|   |                  CSPRNG Subsystem & SIPHASH-2-4 ISN                     |   |
|   |          Hardware RDRAND / RDSEED + Jitter + Secret Key                 |   |
|   +-------------------------------------------------------------------------+   |
+---------------------------------------------------------------------------------+
```

#### Actor A: Off-Path Network Attacker
- **Capabilities**: Can send IP packets to ELSEA OS with spoofed source IP addresses, but cannot observe reply packets on the wire (blind attacker).
- **Objectives**: Inject false TCP resets (`RST`), forge TCP data into established streams, or poison DNS caches via blind UDP query ID guessing.
- **Countermeasures**:
  - Cryptographically unpredictable TCP Initial Sequence Numbers (RFC 6528 / RFC 9293).
  - Randomized DNS transaction IDs (16-bit entropy) and randomized source ports.

#### Actor B: Adjacent Local Network Attacker (Same L2 Subnet)
- **Capabilities**: Can eavesdrop on broadcasts, inject raw Ethernet frames, broadcast ARP replies, and send rogue DHCP offers.
- **Objectives**: Redirect traffic via ARP cache poisoning, issue false default gateways/DNS servers, or flood the network interface to exhaust packet buffers.
- **Countermeasures**:
  - Strict ARP validation (valid unicast IP, non-multicast/non-broadcast source MAC).
  - Bounded ARP and routing tables (fixed slot capacities, zero heap reallocations).
  - Bounded DHCP state machine with timeout transitions.

#### Actor C: Malicious or Compromised Local Ring 3 Process
- **Capabilities**: Can execute arbitrary user-space machine code, invoke any system call with arbitrary registers, forge file descriptors, and spawn threads.
- **Objectives**: Elevate privileges to UID 0, access sockets belonging to other processes, reconfigure network parameters, crash the kernel, or leak kernel memory addresses.
- **Countermeasures**:
  - Strict user-pointer address validation (rejecting null page `< 0x1000` and kernel-space `>= 0xFFFF800000000000ULL`).
  - Mandatory process ownership validation (`s->owner_pid == cur->pid`).
  - Strict privilege enforcement (`cur->uid == 0` for configuration syscalls).
  - Integer overflow prevention on buffer length parameters.
