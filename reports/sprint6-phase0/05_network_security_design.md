# ELSEA OS – Sprint 6 Phase 0: Report 05
# Network Security Architecture, Memory Isolation & Attack Resilience

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Focus:** Packet Sanitization, Resource Limits, Memory Isolation & IOMMU Security Gap  

---

## 1. Executive Summary

Introducing a network stack introduces external, untrusted input into the operating system. This document defines the security architecture, input sanitization policies, resource throttling, memory protection, and defensive measures designed to ensure that ELSEA OS remains resilient against remote attacks, packet floods, malformed frames, and memory exhaustion.

---

## 2. Defensive Packet Sanitization & Validation

All incoming frames must pass through a strict filter pipeline before higher protocol layers process their contents:

```
[Raw Physical DMA Frame]
         |
         v
[Layer 1 Filter: Length & Bounds] -----> [Reject: Oversize >1518B or Undersize <60B]
         |
         v
[Layer 2 Filter: MAC & EtherType] -----> [Reject: Non-matching MAC / Unknown EtherType]
         |
         v
[Layer 3 Filter: IP Header & Checksum] -> [Reject: Bad Checksum / IHL < 5 / Len Mismatch]
         |
         v
[Layer 4 Filter: Port & Protocol Demux]-> [Reject: Bad TCP/UDP Checksum / Closed Port]
         |
         v
[Socket / Userspace Delivery]
```

### 2.1 Frame Length & Boundary Verification
- **Minimum Length:** Ethernet standard mandates a minimum frame size of 64 bytes (including 4-byte CRC) or 60 bytes (excluding CRC). Any frame reported $< 60\text{ bytes}$ is immediately discarded.
- **Maximum Length:** Maximum standard Ethernet MTU is 1514 bytes (excluding FCS) or 1518 bytes (including FCS). Frames exceeding 1518 bytes (jumbo frames) are rejected to prevent buffer overflow attacks.
- **Descriptor Length Clamping:** The driver validates that the length reported in `e1000_rx_desc_t.length` does not exceed the allocated buffer capacity ($2048\text{ bytes}$).

### 2.2 IP Layer Input Sanitization (RFC 791)
- **Version Enforcement:** The high nibble of the first byte must equal `4`. Any other value is dropped.
- **Internet Header Length (IHL):** $\text{IHL} \ge 5$ (minimum 20 bytes). If $\text{IHL} < 5$, packet is dropped.
- **Total Length Verification:** The packet's `Total Length` field must be $\le \text{received frame length} - 14$. If `Total Length` exceeds actual received bytes, packet is truncated/malformed $\rightarrow$ dropped.
- **Ones' Complement Checksum:** Header checksum is verified before examining addresses or payload. Corrupt checksums are dropped without logging (to prevent log spam during attacks).
- **Land Attack Defense:** Packets where `SourceIP == DestinationIP` are dropped immediately.
- **Broadcast Source Defense:** Packets where `SourceIP` is `255.255.255.255` or a multicast/broadcast address are dropped.

### 2.3 Ping of Death & Fragment Attacks
- Initial implementation enforces Don't Fragment (`DF = 1`) and rejects fragmented packets (`More Fragments == 1` or `Fragment Offset > 0`). This completely eliminates the threat of Ping of Death, teardrop, or overlapping fragment reassembly vulnerabilities.

---

## 3. Resource Throttling & Queue Management

### 3.1 Receive Queue Backpressure
- Fixed maximum RX queue capacity: 128 packets.
- If the protocol stack falls behind under an intense packet storm (e.g. broadcast storm), new incoming packets are dropped at the hardware ring boundary (`rx_dropped++`).
- Buffer allocation is bounded: The driver uses a pre-allocated static pool of physical buffers, guaranteeing that incoming network traffic can **never exhaust the kernel heap**.

### 3.2 Transmit Queue Safety
- Fixed TX ring capacity: 64 packets.
- If userspace generates packets faster than the hardware can transmit, `transmit()` returns `BLOCK_ERR_TIMEOUT` or blocks the calling thread until descriptors are written back.
- Deadlock Prevention: A bounded timeout watchdog (500 ms) checks for transmit ring hangs; if a packet fails to transmit within the timeout, the controller resets the TX ring cleanly.

### 3.3 TCP State & SYN Flood Mitigation
- **Connection Backlog:** Listening sockets enforce a strict backlog limit ($\le 16$ pending connections).
- **SYN Timeout:** Half-open connections in `SYN_RECEIVED` state expire and are purged after 15 seconds.
- **SYN Cookies:** Under high connection request rates, the initial sequence number is computed cryptographically from the peer IP, port, and a secret kernel seed:
  $$\text{ISN} = \text{Hash}(\text{ClientIP}, \text{ClientPort}, \text{ServerIP}, \text{ServerPort}, \text{Timestamp}, \text{Secret})$$
  This eliminates state allocation for unacknowledged SYN packets.

---

## 4. Kernel Memory Isolation

- **Privilege Separation:** Userspace processes running in Ring 3 (CPL = 3) are strictly prohibited from accessing raw network descriptor rings or physical packet DMA buffers.
- **Safe Copy Boundary:** Network data is transferred between kernel space and userspace exclusively via system calls (`sys_send`, `sys_recv`) with mandatory pointer validation:
  ```c
  if (!syscall64_validate_user_ptr(user_buffer, length)) {
      return -EFAULT;
  }
  ```
- **Socket Isolation:** A process can only access sockets it created; file descriptor indices are private to each `process64_t`.

---

## 5. The IOMMU / Intel VT-d Security Gap

### 5.1 Vulnerability Analysis
- In standard x86-64 PCs without active VT-d DMAR (DMA Remapping), the PCI bus allows bus-mastering devices to issue DMA read and write transactions directly to physical memory addresses without translation or page permission checks.
- If a network controller's firmware were compromised, or if an attacker exploited a rogue PCI peripheral, the hardware could theoretically issue DMA writes into kernel text or page tables, bypassing CPU-level Ring 0/Ring 3 paging protections.

### 5.2 Software Mitigation in ELSEA OS
Until native Intel VT-d DMAR drivers are introduced in future development, ELSEA OS implements strict software mitigations:
1. **Physical Address Clamping:** The DMA allocator only allocates buffers within a designated, isolated physical memory zone below 4 GiB (`pmm64_alloc_frames_aligned`).
2. **Deterministic Buffer Pools:** Descriptors are programmed solely with physical pointers to verified `net_buf_t` structures.
3. **Bus Master Control:** Bus mastering is only enabled on validated, recognized PCI network devices during driver initialization.
4. **Future VT-d Roadmap:** Sprint 7 will introduce an ACPI DMAR table parser and basic VT-d page tables to enforce hardware-level DMA domain isolation.
