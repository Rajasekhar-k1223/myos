# Sprint 6 Phase 5: Known Limitations & Future Work

## 1. Architectural Scope Boundaries

The following capabilities are deliberately excluded from Sprint 6 Phase 5 per architectural instructions:

1. **IPv6 / AAAA Records**:
   - The current network stack operates strictly under IPv4.
   - AAAA record queries are not generated; if received in an answer section, they are safely ignored.

2. **TCP Fallback (Truncation / TC Flag)**:
   - Queries exceeding standard UDP payload limits (512 bytes) that return with `TC = 1` are not retried over TCP.
   - TCP transport will be implemented in subsequent phases.

3. **CNAME Canonical Name Chaining**:
   - The resolver resolves primary A records directly.
   - CNAME chain chasing across recursive queries is slated for future enhancements.

4. **Cryptographic DNS Security (DNSSEC)**:
   - RFC 4033/4034/4035 signature validation is not performed.
   - Protection against spoofing relies on Transaction ID matching and local network boundaries.

5. **Encrypted Transports (DoT / DoH)**:
   - DNS over TLS (port 853) and DNS over HTTPS (port 443) are omitted.
   - Requires userspace TLS library integration.

6. **Desktop GUI Network Applet**:
   - DNS statistics and configuration are exposed via the serial console and `nslookup` command utility.
   - Graphical network managers will be integrated into the desktop shell in a later sprint.
