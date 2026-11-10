# ELSEA OS – Sprint 6 Phase 0: Report 06
# QEMU Virtual Network Testing Strategy & Automated Test Plan

**Audit Date:** 2026-11-10  
**Auditor:** Antigravity Automated Verification Agent  
**Testing Methodology:** QEMU Virtual Environment with SLIRP, PCAP Capture & Socket Pair Test Fixtures  

---

## 1. Testing Framework Overview

To validate the native networking stack deterministically without requiring physical routers or cabling, ELSEA OS employs a **QEMU-First Testing Strategy**.

QEMU provides rich, reproducible network emulation:
- **User-Mode Networking (SLIRP):** Simulates a virtual router (`10.0.2.2`), DNS server (`10.0.2.3`), and DHCP server (`10.0.2.2`), assigning the guest IP `10.0.2.15/24`.
- **PCAP Packet Dump Logging:** Direct recording of every transmitted and received frame via `-object filter-dump`.
- **Socket / TAP Redirection:** Allows host-side test scripts to inject raw frames and verify protocol responses.

---

## 2. QEMU Command-Line Network Configuration

The standard QEMU execution line for network testing:

```bash
qemu-system-x86_64 \
    -M q35 \
    -cpu max \
    -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE.fd \
    -drive format=raw,file=uefi_disk.img \
    -netdev user,id=net0,net=10.0.2.0/24,dhcpstart=10.0.2.15,dns=10.0.2.3 \
    -device e1000,netdev=net0,mac=52:54:00:12:34:56 \
    -object filter-dump,id=dump0,netdev=net0,file=/tmp/elsea_net.pcap \
    -serial file:/tmp/elsea_net_serial.log \
    -display none
```

---

## 3. Comprehensive Fourteen-Test Network Test Matrix

| Test ID | Test Category | Objective | Verification Method | Expected Test Outcome |
| :---: | :--- | :--- | :--- | :--- |
| **NET-01** | **Device Discovery** | Detect Intel 82540EM on PCI bus | Check PCI scan log for `0x8086:0x100E` | `[PCI64] Found Network Controller at 0:3.0` |
| **NET-02** | **MMIO & Register Init**| Map BAR0, reset controller, enable bus master | Read `CTRL.RST == 0`, read status register | `[E1000] Controller reset OK, STATUS=0x80080783` |
| **NET-03** | **EEPROM MAC Read** | Retrieve MAC address from EEPROM | Compare read MAC to QEMU assigned MAC | MAC matches `52:54:00:12:34:56` |
| **NET-04** | **Link Status Check** | Detect link state change | Check `STATUS.LU` (Link Up) bit 1 | `[E1000] Link is UP (1000 Mbps Full-Duplex)` |
| **NET-05** | **Ethernet Transmit** | Transmit raw Ethernet broadcast frame | Inspect `/tmp/elsea_net.pcap` with Wireshark/Scapy | Packet observed in PCAP with valid CRC |
| **NET-06** | **ARP Resolution** | Broadcast ARP request for `10.0.2.2` | Inspect received ARP reply in serial log | Gateway MAC resolved and added to ARP cache |
| **NET-07** | **IPv4 Construction** | Construct IPv4 packet with correct checksum | Verify IP checksum in Wireshark | IP Checksum verified valid (`0x0000` diff) |
| **NET-08** | **ICMP Echo Ping** | Ping virtual gateway `10.0.2.2` | Receive Echo Reply (Type 0) with matching ID | `64 bytes from 10.0.2.2: icmp_seq=1 time=0.8ms` |
| **NET-09** | **UDP Transmission** | Transmit UDP datagram to port 12345 | Host receives datagram on redirected port | UDP payload matches transmitted test string |
| **NET-10** | **DHCP Client DORA** | Acquire dynamic IP via DHCP | Complete Discover, Offer, Request, Ack | IP configured as `10.0.2.15`, Gateway `10.0.2.2` |
| **NET-11** | **DNS Resolution** | Query A record for `example.com` via `10.0.2.3`| Parse DNS response payload | Resolved IP address extracted correctly |
| **NET-12** | **TCP 3-Way Handshake**| Connect to virtual host TCP server | SYN $\rightarrow$ SYN-ACK $\rightarrow$ ACK transition | Socket state transitions to `ESTABLISHED` |
| **NET-13** | **Malformed Packets** | Inject runt packets (<60B), bad checksums | Verify kernel rejects without panic | Injected corrupt frames dropped safely |
| **NET-14** | **Buffer Leak Check** | Transmit/Receive 10,000 packets | Monitor `dma64_get_stats` buffer counts | `active_buffers` equals baseline count (0 leak) |

---

## 4. Test Harness Script Architecture (`test_sprint6_phase1_e1000.py`)

An automated Python test harness will orchestrate QEMU execution:
1. Spawns QEMU instance with `-netdev user` and `-object filter-dump`.
2. Monitors serial console output via non-blocking regex patterns.
3. Uses the `scapy` Python library to parse the generated PCAP capture file:
   ```python
   packets = rdpcap('/tmp/elsea_net.pcap')
   assert any(p.haslayer(ARP) and p[ARP].pdst == '10.0.2.2' for p in packets)
   ```
4. Asserts that all protocol states transition correctly.
5. Terminates QEMU cleanly, generates `reports/sprint6-phaseX/test_results.json`, and records raw logs.

---

## 5. Non-Fabrication Rule Enforcement

In strict compliance with Section 6 directives:
- No network test will be marked `PASS` without raw serial output and matching PCAP packet capture evidence.
- Until Sprint 6 implementation begins, all networking test items remain marked **`PLANNED / NOT_TESTED`**.
