# Sprint 6 Phase 5: Native nslookup Diagnostic Utility

## 1. Overview & Invocation Syntax

ELSEA OS includes a native diagnostic utility, `dns64_nslookup()`, accessible from the kernel console and command interface:

```text
Usage: nslookup <domain> [--server <ip>] [--flush] [--cache]
```

### Supported Modes:
1. **Standard Resolution**: Queries the configured primary DNS server for a domain name.
   ```text
   nslookup example.com
   ```
2. **Custom Server Query**: Bypasses the default server and directs the query to a user-specified IPv4 address.
   ```text
   nslookup --server 8.8.8.8 example.com
   ```
3. **Cache Table Inspection**: Dumps all active slots in the kernel DNS cache with remaining TTL.
   ```text
   nslookup --cache
   ```
4. **Cache Invalidation**: Flushes all cached domain records.
   ```text
   nslookup --flush
   ```

## 2. Command Output Format

### Successful Resolution Output
```text
ELSEA OS DNS Lookup

Server: 10.0.2.3
Name:   example.com

Address:    93.184.216.34
Query time: 12 ms
Status:     SUCCESS
```

### Cache Dump Output (`--cache`)
```text
ELSEA OS DNS Cache Table:
Slot Domain                           Address         TTL (s)  Rem (s)  Type
---- -------------------------------- --------------- -------- -------- --------
00   example.com                      93.184.216.34   300      298      A (Positive)
01   multi.test.com                   1.2.3.4         300      299      A (Positive)
Active Cache Entries: 2 / 32
```

## 3. Telemetry and Query Latency Measurement

The `nslookup` command measures round-trip resolution latency in milliseconds using the kernel scheduler tick counter (`scheduler64_get_ticks()`), providing precise network telemetry for diagnosis.
