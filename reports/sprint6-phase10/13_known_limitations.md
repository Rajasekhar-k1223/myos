# ELSEA OS – Sprint 6 Phase 10: Known Limitations

## 1. Scope & Protocol Boundaries

The Sprint 6 networking stack is a native, self-contained implementation designed specifically for x86-64 UEFI Long Mode and Intel 82540EM hardware. The following intentional scope boundaries and limitations exist in Sprint 6 Release Candidate 1:

### A. Security & Cryptographic Limits
1. **Software Entropy Fallback**:
   - In environments lacking CPUID `RDSEED` or `RDRAND`, the CSPRNG falls back to cycle jitter, timer ticks, and MAC addresses.
   - This fallback is **not cryptographically secure** against determined off-path adversaries.
   - Consequently, **Production Security Readiness is BLOCKED** until verified on physical hardware with hardware TRNG.

2. **TLS / HTTPS Transport**:
   - Sprint 6 implements cleartext TCP and UDP transport.
   - Native Transport Layer Security (TLS 1.3 / HTTPS) is deferred to future sprints. Cleartext passwords or tokens sent over TCP sockets are subject to interception on untrusted local networks.

### B. Protocol & Feature Limitations
1. **Single NIC Support**:
   - The current network interface layer (`netif64`) binds exclusively to the primary detected Intel 82540EM adapter (`eth0`). Multiple physical NICs or bonding/bridging are not supported.

2. **IPv4 Only (No IPv6)**:
   - Addressing and routing are strictly IPv4 (32-bit). IPv6 packet parsing and neighbor discovery are not implemented.

3. **No IP Fragmentation / Reassembly**:
   - Packets exceeding the standard Ethernet MTU (1500 bytes) are discarded or truncated; fragmentation is not performed.

4. **TCP Feature Boundaries**:
   - RFC 9293 core connection management, sliding window flow control, and simple retransmission are implemented.
   - Advanced congestion control algorithms (such as CUBIC or BBR), Selective Acknowledgments (SACK), and TCP Window Scaling are not implemented.

5. **Socket Table Capacity Limit**:
   - The kernel maintains a static global descriptor table of **32 sockets** (`g_socket_table[32]`). Applications attempting to open a 33rd concurrent socket receive `-EMFILE`.

6. **Single-Threaded Process Socket Blocking**:
   - Processes are currently single-threaded. If a user application initiates a blocking `sys_connect()` to its own listening port within the same process, it will block indefinitely because the listening loop cannot run concurrently. Local IPC should use standard pipes or non-blocking polling.

### C. Wireless and Peripheral Boundaries
- **No Wi-Fi / 802.11**: Wireless adapters and WPA supplicants are out of scope.
- **No Bluetooth HCI Networking**: Bluetooth PAN/BNEP is out of scope.
