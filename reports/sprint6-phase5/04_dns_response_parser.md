# Sprint 6 Phase 5: DNS Response Parser & Name Compression

## 1. Response Validation Pipeline

Incoming DNS response packets delivered to `dns_rx_handler()` undergo a strict validation sequence:
1. **Minimum Length Check**: Payload must be at least `sizeof(dns_header_t)` (12 bytes).
2. **Transaction ID Matching**: The 16-bit `id` in the header must match `s_query_xid` of the active query. Stale or spoofed replies are rejected.
3. **QR Bit Verification**: Header bit 15 (`QR`) must be `1` (indicating a response). Queries arriving on port 53100 are dropped.
4. **RCODE Assessment**:
   - `0` (`DNS_RCODE_NOERROR`): Proceed to answer parsing.
   - `2` (`DNS_RCODE_SERVFAIL`): Log error, increment `servfail_recv`, abort query.
   - `3` (`DNS_RCODE_NXDOMAIN`): Log error, increment `nxdomain_recv`, insert negative cache entry (TTL 60s), abort query.
   - Other non-zero codes: Return failure immediately.
5. **Question Section Traversal**: Traverses `QDCOUNT` questions to calculate the byte offset where the Answer section begins.

## 2. DNS Name Compression Pointer Handling (RFC 1035 §4.1.4)

RFC 1035 compresses domain names by replacing recurring suffixes with 2-byte pointers.
A pointer is identified by having its two most significant bits set (`0xC0` mask):
```text
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
| 1  1|                OFFSET                   |
+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+--+
```

### Safety and Security Controls
The parser in `dns_decode_name()` prevents infinite loops, recursive overflows, and memory faults using three safeguards:
1. **Loop Protection**: A maximum jump counter (`max_jumps = 10`) terminates decoding with `-2` if cyclic compression pointers are encountered.
2. **Boundary Validation**: Pointer offsets are checked against the total packet length (`ptr_offset >= pkt_len`); out-of-bounds pointers are rejected with `-1`.
3. **Buffer Clamping**: Decoded names are clamped to `max_name_len` to prevent stack or buffer overruns.

## 3. Answer Section Traversal & A-Record Extraction

The answer parser iterates through `ANCOUNT` resource records:
- Decodes the record domain name.
- Verifies header bounds (`offset + 10 <= pkt_len`).
- Reads `TYPE` (16-bit), `CLASS` (16-bit), `TTL` (32-bit), and `RDLENGTH` (16-bit).
- If `TYPE == DNS_TYPE_A` (1), `CLASS == DNS_CLASS_IN` (1), and `RDLENGTH == 4`:
  - Extracts the 4-byte IPv4 address.
  - Caches the resolved mapping via `dns_cache_insert_locked()`.
  - Marks query resolution successful.
