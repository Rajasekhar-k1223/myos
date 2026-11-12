# ELSEA OS — Sprint 6 Phase 2: Report 03
# Ethernet Frame Ingress & Egress Processing

## 1. Executive Summary

This report provides the low-level processing mechanics for Ethernet frame transmission (egress) and frame reception (ingress) implemented in `src/arch/x86_64/net/ethernet64.c`.

---

## 2. Ingress Processing Pipeline (`ethernet64_receive`)

When an Ethernet frame arrives from the network hardware (dispatched by `e1000_poll_rx()`), it enters `ethernet64_receive()`:

```
[Hardware Frame Ingress]
           │
           ▼
[1. Length Gate] ─── Length < 14B or > 1518B ───► [Drop & rx_malformed++]
           │
           ▼ (Valid 14..1518B)
[2. Destination MAC Filter]
     ├── Destination == FF:FF:FF:FF:FF:FF (Broadcast) ──► ACCEPT
     ├── Destination[0] & 0x01 == 1 (Multicast)       ──► ACCEPT
     ├── Destination == dev->mac_addr (Local Unicast)  ──► ACCEPT
     └── Other Host Unicast MAC                       ──► [Drop & rx_dest_filtered++]
           │
           ▼
[3. Protocol Demultiplexing] (ntohs(ethertype))
     ├── 0x0806 (ARP)   ──► arp64_receive() & rx_arp++
     ├── 0x0800 (IPv4)  ──► IPv4 Pipeline & rx_ipv4++
     └── Other          ──► [Drop & rx_unknown_ethertype++]
```

### 2.1 Destination Filtering Verification
To prevent unnecessary CPU utilization and prevent potential side-channel inspection of other nodes' traffic on hubbed networks, frames addressed to foreign unicast MAC addresses are immediately discarded without invoking Layer 3 protocol decoders.

- Verified by unit test **`TEST-P2-04`**: injecting a unicast frame addressed to `00:11:22:33:44:55` resulted in immediate filtering with `rx_dest_filtered` incremented and zero protocol dispatch.

---

## 3. Egress Processing Pipeline (`ethernet64_send`)

When an upper protocol layer wishes to transmit data, it calls:
```c
int ethernet64_send(net_device_t* dev, const uint8_t dest_mac[ETH_ALEN],
                    uint16_t ethertype, const void* payload, size_t payload_len);
```

### 3.1 Step-by-Step Egress Stages:
1. **Parameter Validation**:
   - Rejects NULL device, NULL destination, or NULL payload pointer.
   - Enforces `payload_len <= ETH_MAX_PAYLOAD` (1500 bytes).
2. **Zero MAC Rejection**:
   - Checks if `dest_mac == 00:00:00:00:00:00`. If so, aborts with `-1`.
3. **Header Construction**:
   - `hdr->dest_mac = dest_mac`
   - `hdr->src_mac = dev->mac_addr` (automatically sourced from hardware)
   - `hdr->ethertype = htons(ethertype)`
4. **Payload Copy & Wire Padding**:
   - Payload is copied immediately following the 14-byte Ethernet header.
   - If total frame size < 60 bytes, the remainder up to byte 60 is padded with zeros.
5. **Driver Submission**:
   - Submits the contiguous frame to `dev->ops.transmit(dev, frame, frame_len)`.
   - On success, updates `tx_frames` and `tx_bytes`.

---

## 4. Telemetry & Counters

The Ethernet layer exposes full telemetry via `ethernet64_get_stats()`:

```c
typedef struct {
    uint64_t rx_frames;
    uint64_t tx_frames;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_arp;
    uint64_t rx_ipv4;
    uint64_t rx_unknown_ethertype;
    uint64_t rx_dest_filtered;
    uint64_t rx_malformed;
    uint64_t tx_errors;
} eth_stats_t;
```
