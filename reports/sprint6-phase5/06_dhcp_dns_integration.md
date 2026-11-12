# Sprint 6 Phase 5: DHCP DNS Integration & Configuration Hierarchy

## 1. Dynamic Server Acquisition via DHCP Option 6

During system initialization:
1. The kernel DHCP client negotiates an IPv4 lease with the local network server.
2. In the `DHCPACK` frame, Option 6 (Domain Name Server) delivers the DNS server address.
3. In QEMU SLIRP user-mode networking, the DHCP server advertises DNS relay `10.0.2.3`.
4. `dhcp64_apply_configuration()` registers this IP address into `netif_t.dns_servers[0]`.

## 2. Configuration Hierarchy & Precedence

When `dns_lookup()` or `dns_lookup_ex()` resolves a domain name, the target server is selected via `dns64_get_server()` following strict precedence:
1. **Explicit Lookup Server Parameter**: If specified (e.g. `nslookup --server 8.8.8.8 example.com`), the query directly targets that address.
2. **Dynamic DHCP Option 6 Server**: If `netif_get_default()` has a non-zero `dns_servers[0]`, it is utilized as the primary resolver.
3. **Static Kernel Configuration**: If configured via `dns64_set_server()`, static primary and secondary servers override defaults.
4. **Fallback Default**: `10.0.2.3` (default virtual gateway DNS relay).

## 3. Secondary DNS Fallback Architecture

The resolver architecture supports dual DNS server configurations:
```c
int dns_lookup(const char* domain, uint8_t ip_out[4]) {
    uint8_t pri[4], sec[4];
    dns64_get_server(pri, sec);

    /* Try Primary DNS */
    int res = dns_lookup_ex(domain, pri, DNS_DEFAULT_TIMEOUT_MS, ip_out);
    if (res == 0) return 0;

    /* Fallback to Secondary DNS if Primary timed out and Secondary exists */
    static const uint8_t ZERO[4] = {0, 0, 0, 0};
    if (res == -2 && memcmp(sec, ZERO, 4) != 0) {
        serial64_printf("[DNS] Falling back to secondary DNS %u.%u.%u.%u\n",
                        sec[0], sec[1], sec[2], sec[3]);
        return dns_lookup_ex(domain, sec, DNS_DEFAULT_TIMEOUT_MS, ip_out);
    }
    return res;
}
```

## 4. DHCP Lease Renewal & DNS Server Updates

When the DHCP client undergoes renewal (T1 timer at 50% lease) or re-binding (T2 timer at 87.5% lease):
- If the DHCP server modifies Option 6 in subsequent ACK frames, `netif64_set_dns()` atomically updates the active DNS server address.
- `dns_lookup()` reads dynamically from `netif_get_default()`, instantly adopting the updated server without requiring resolver re-initialization.
