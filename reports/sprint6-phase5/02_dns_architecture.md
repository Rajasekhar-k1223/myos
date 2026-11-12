# Sprint 6 Phase 5: DNS Architecture & Subsystem Layout

## 1. Subsystem Architecture Overview

ELSEA OS implements an RFC 1035 compliant Domain Name System (DNS) resolver engine embedded within the x86-64 Long Mode kernel.

```
+-------------------------------------------------------------+
|              User / Diagnostic Command: nslookup            |
+-------------------------------------------------------------+
                              |
                              v
+-------------------------------------------------------------+
|                     dns_lookup() API                        |
+-------------------------------------------------------------+
         |                                          ^
         v                                          |
+------------------+     [Cache Miss]     +--------------------+
|  dns_cache_t     | -------------------> | Query Construction |
|  (32-entry LRU)  |                      | (RFC 1035 QNAME)   |
+------------------+                      +--------------------+
         | [Cache Hit]                              |
         v                                          v
+------------------+                      +--------------------+
| Return IPv4 Addr |                      | UDP Transmission   |
+------------------+                      | (Port 53 / 53100)  |
                                          +--------------------+
                                                    |
                                                    v
                                          +--------------------+
                                          | Inbound Handler    |
                                          | (dns_rx_handler)   |
                                          +--------------------+
                                                    |
                                                    v
                                          +--------------------+
                                          | Strict Parser &    |
                                          | Compression Check  |
                                          +--------------------+
```

## 2. Core Architectural Principles

1. **Strict RFC 1035 Compliance**: Header flags, length-prefixed QNAME encoding, question section layout, compression pointer decoding, and answer resource record extraction.
2. **Deterministic Memory Footprint**: No dynamic memory allocations during runtime lookups. Cache and query buffers are statically bounded at compile time.
3. **Defense-in-Depth Parsing**: Explicit hop counters (maximum 10 pointer jumps) to reject compression cycles, boundary checking on every offset increment, and rejection of out-of-bounds pointers.
4. **Dynamic Configuration with Static Fallback**: Resolver queries `netif_get_default()` for DHCP-provided DNS servers (`10.0.2.3`), falling back to static primary/secondary configurations if DHCP is absent.
5. **Atomic Caching with Safe TTL**: Bounded LRU cache enforces a 5-second minimum TTL (preventing query storms) and 86400-second maximum TTL, plus 60-second bounded negative caching for NXDOMAIN results.
