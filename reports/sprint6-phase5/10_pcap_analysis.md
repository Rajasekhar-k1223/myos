# Sprint 6 Phase 5: PCAP Wire Traffic Analysis

## 1. Capture Overview

- **PCAP File**: `reports/sprint6-phase5/evidence/test_sprint6_p5.pcap`
- **Total Captured Packets**: 23
- **Network Interface**: Virtual Intel e1000 (MAC `52:54:00:12:34:56`)
- **DNS Server**: Virtual Gateway DNS Relay `10.0.2.3` (MAC `52:55:0a:00:02:03`)

## 2. DNS Wire Protocol Exchange Breakdown

```text
ELSEA OS (10.0.2.15:53100)                    SLIRP DNS Relay (10.0.2.3:53)
         |                                                 |
         | -------- ARP Request: Who has 10.0.2.3? ------> |
         | <------- ARP Reply: 10.0.2.3 is at 52:55... --- |
         |                                                 |
         | -------- DNS Query: example.com (Type A) -----> |
         |          [UDP dst_port: 53, XID: 0x6e52, RD: 1] |
         |                                                 |
         | <------- DNS Response: example.com A -------- |
         |          [UDP src_port: 53, XID: 0x6e52, QR: 1] |
         |          [Answer: 93.184.216.34, TTL: 300]      |
```

### 2.1 Outbound Query Frame (Frame #20)
- **Ethernet**: Source `52:54:00:12:34:56`, Destination `52:55:0a:00:02:03`, EtherType `0x0800` (IPv4).
- **IPv4**: Source `10.0.2.15`, Destination `10.0.2.3`, Protocol `17` (UDP), Length `57` bytes.
- **UDP**: Source Port `53100`, Destination Port `53`, Length `37` bytes, Checksum verified.
- **DNS Header**:
  - `ID`: `0x6e52`
  - `Flags`: `0x0100` (`RD = 1`, `QR = 0`, `Opcode = 0`)
  - `QDCOUNT`: `1`, `ANCOUNT`: `0`, `NSCOUNT`: `0`, `ARCOUNT`: `0`
- **DNS Question**:
  - `QNAME`: `\x07example\x03com\x00`
  - `QTYPE`: `0x0001` (A)
  - `QCLASS`: `0x0001` (IN)

### 2.2 Inbound Response Frame (Frame #21)
- **Ethernet**: Source `52:55:0a:00:02:03`, Destination `52:54:00:12:34:56`, EtherType `0x0800`.
- **IPv4**: Source `10.0.2.3`, Destination `10.0.2.15`, Protocol `17` (UDP), Length `103` bytes.
- **UDP**: Source Port `53`, Destination Port `53100`, Length `83` bytes.
- **DNS Header**:
  - `ID`: `0x6e52` (exact match with query XID)
  - `Flags`: `0x8180` (`QR = 1`, `RD = 1`, `RA = 1`, `RCODE = 0 NOERROR`)
  - `QDCOUNT`: `1`, `ANCOUNT`: `1`
- **DNS Answer Section**:
  - `NAME`: Compression pointer `0xC0 0x0C` (points to QNAME `example.com` at offset 12)
  - `TYPE`: `0x0001` (A)
  - `CLASS`: `0x0001` (IN)
  - `TTL`: `300` seconds
  - `RDLENGTH`: `4` bytes
  - `RDATA`: `93.184.216.34` (valid IPv4 address)

## 3. Dissection Summary
The PCAP wire capture confirms end-to-end functionality: proper ARP resolution, well-formed UDP datagrams, correct RFC 1035 message encoding, valid server response, and accurate extraction of the resolved A-record.
