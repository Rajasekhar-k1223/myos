# ELSEA OS — Sprint 6 Phase 2: Report 02
# Native Ethernet Layer 2 Design & Architecture

## 1. Executive Summary

Sprint 6 Phase 2 establishes the native Ethernet Layer 2 subsystem in ELSEA OS, decoupling low-level NIC drivers (such as Intel e1000) from higher-layer network protocols (ARP and future IPv4/ICMP/TCP/UDP).

The Ethernet layer is implemented in:
- Header: `src/arch/x86_64/net/ethernet64.h`
- Implementation: `src/arch/x86_64/net/ethernet64.c`
- Endianness Helpers: `src/arch/x86_64/net/net_endian64.h`

---

## 2. Framing Specification & Format

ELSEA OS implements **Ethernet II framing** (RFC 894), the universal framing standard for modern IPv4 and ARP networking:

```
+──────────────────────────+──────────────────────────+────────────+─────────────────────+
| Destination MAC (6 bytes)|  Source MAC (6 bytes)    |  EtherType |  Payload (46-1500B) |
+──────────────────────────+──────────────────────────+────────────+─────────────────────+
|<──────────────────────── 14-byte Header ───────────>|
```

### 2.1 C Header Structure (`eth_header_t`)

```c
#define ETH_ALEN           6
#define ETH_HLEN           14
#define ETH_MIN_FRAME_LEN  60
#define ETH_MAX_FRAME_LEN  1518
#define ETH_MAX_PAYLOAD    1500

#define ETHERTYPE_IPV4     0x0800
#define ETHERTYPE_ARP      0x0806
#define ETHERTYPE_IPV6     0x86DD

#pragma pack(push, 1)
typedef struct {
    uint8_t  dest_mac[ETH_ALEN];
    uint8_t  src_mac[ETH_ALEN];
    uint16_t ethertype;          /* Big-endian network byte order */
} eth_header_t;
#pragma pack(pop)
```

---

## 3. Subsystem Architecture

```mermaid
flowchart TD
    subgraph Hardware_Layer["Hardware Layer"]
        E1000["Intel 82540EM (e1000) Driver"]
    end

    subgraph Layer_2["Ethernet Layer 2 (ethernet64)"]
        DEV["net_device_t (eth0)"]
        RX["ethernet64_receive()"]
        TX["ethernet64_send()"]
        FILTER["MAC Address Filter<br/>(Bcast, Mcast, Exact Local)"]
        DEMUX["EtherType Demux<br/>(0x0806 ARP, 0x0800 IPv4)"]
    end

    subgraph Layer_3["Protocol Layer"]
        ARP["arp64_receive()<br/>ARP Engine"]
        IP["IPv4 Handler<br/>(Phase 3)"]
        DROP["Unsupported Protocol<br/>(Drop & Counter)"]
    end

    E1000 -- Inbound Frames --> RX
    RX --> FILTER
    FILTER -- Valid --> DEMUX
    DEMUX -- 0x0806 --> ARP
    DEMUX -- 0x0800 --> IP
    DEMUX -- Other --> DROP

    ARP -- Transmit Reply/Req --> TX
    IP -- Transmit Packet --> TX
    TX --> DEV
    DEV --> E1000
```

---

## 4. Key Design Decisions

1. **Strict Wire Padding**:
   Ethernet specifications require frames on the physical wire to be at least 64 bytes (including 4-byte CRC), or 60 bytes before CRC. `ethernet64_send()` automatically zero-pads short payloads (e.g. 28-byte ARP packets) up to 60 bytes to guarantee compliance across all switches and virtualization platforms.
2. **Defensive MAC Validation**:
   `ethernet64_send()` explicitly validates the destination MAC, rejecting all-zero destination addresses (`00:00:00:00:00:00`) before submitting to the driver ring.
3. **Big-Endian Conversion**:
   All EtherType comparisons and assignments utilize inline GCC intrinsic byte swaps (`htons`/`ntohs` via `__builtin_bswap16`), ensuring correct wire ordering.
4. **Lock Isolation**:
   `ethernet64` maintains its own dedicated spinlock (`s_eth_lock`) guarding telemetry statistics (`eth_stats_t`), avoiding lock contention with the NIC ring spinlocks.
