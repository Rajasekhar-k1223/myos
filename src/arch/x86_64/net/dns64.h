#ifndef ELSEA_X86_64_DNS64_H
#define ELSEA_X86_64_DNS64_H

#include "net_device.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DNS_PORT              53
#define DNS_CLIENT_PORT_BASE  53100
#define DNS_MAX_NAME_LEN      255
#define DNS_MAX_LABEL_LEN     63
#define DNS_CACHE_MAX         32
#define DNS_DEFAULT_TIMEOUT_MS 2000
#define DNS_MAX_RETRIES       2
#define DNS_MAX_COMP_JUMPS    10

/* RFC 1035 Resource Record Types */
#define DNS_TYPE_A           1   /* IPv4 Host Address */
#define DNS_TYPE_NS          2   /* Authoritative Name Server */
#define DNS_TYPE_CNAME       5   /* Canonical Name */
#define DNS_TYPE_SOA         6   /* Start of Authority */
#define DNS_TYPE_PTR         12  /* Domain Name Pointer */
#define DNS_TYPE_MX          15  /* Mail Exchange */
#define DNS_TYPE_TXT         16  /* Text Strings */
#define DNS_TYPE_AAAA        28  /* IPv6 Host Address (recognized but unsupported) */

/* RFC 1035 Classes */
#define DNS_CLASS_IN         1   /* Internet */

/* RFC 1035 Response Codes (RCODE) */
#define DNS_RCODE_NOERROR    0   /* No error condition */
#define DNS_RCODE_FORMERR    1   /* Format error */
#define DNS_RCODE_SERVFAIL   2   /* Server failure */
#define DNS_RCODE_NXDOMAIN   3   /* Non-existent domain (Name Error) */
#define DNS_RCODE_NOTIMP     4   /* Not implemented */
#define DNS_RCODE_REFUSED    5   /* Query refused */

/* RFC 1035 Header Flags */
#define DNS_FLAG_QR          0x8000 /* Query (0) or Response (1) */
#define DNS_FLAG_OPCODE_MASK 0x7800 /* Opcode (0 = Standard query) */
#define DNS_FLAG_AA          0x0400 /* Authoritative Answer */
#define DNS_FLAG_TC          0x0200 /* TrunCation flag */
#define DNS_FLAG_RD          0x0100 /* Recursion Desired */
#define DNS_FLAG_RA          0x0080 /* Recursion Available */
#define DNS_FLAG_Z_MASK      0x0070 /* Reserved zero bits */
#define DNS_FLAG_RCODE_MASK  0x000F /* Response code mask */

#pragma pack(push, 1)
typedef struct {
    uint16_t id;       /* Identification parameter */
    uint16_t flags;    /* Flags field */
    uint16_t qdcount;  /* Number of question entries */
    uint16_t ancount;  /* Number of resource records in answer section */
    uint16_t nscount;  /* Number of name server records in authority section */
    uint16_t arcount;  /* Number of resource records in additional records section */
} dns_header_t;
#pragma pack(pop)

typedef struct {
    char     domain[128];
    uint8_t  ip_addr[4];
    uint32_t ttl_sec;
    uint64_t created_tick;
    uint64_t expire_tick;
    bool     is_negative;     /* True if cached NXDOMAIN */
    uint32_t access_count;    /* For LRU eviction */
    bool     in_use;
} dns_cache_entry_t;

typedef struct {
    uint64_t queries_sent;
    uint64_t responses_recv;
    uint64_t answers_resolved;
    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t cache_insertions;
    uint64_t cache_evictions;
    uint64_t cache_expirations;
    uint64_t timeouts;
    uint64_t retries;
    uint64_t nxdomain_recv;
    uint64_t servfail_recv;
    uint64_t malformed_dropped;
} dns_stats_t;

/* Subsystem Initialization & Lifecycle */
void dns64_init(void);
void dns64_set_server(const uint8_t primary[4], const uint8_t secondary[4]);
void dns64_get_server(uint8_t primary_out[4], uint8_t secondary_out[4]);

/* Core Name Resolution API */
int  dns_lookup(const char* domain, uint8_t ip_out[4]);
int  dns_lookup_ex(const char* domain, const uint8_t server_ip[4], uint32_t timeout_ms, uint8_t ip_out[4]);
int  dns_lookup_all(const char* domain, uint8_t ips_out[][4], size_t max_ips, size_t* count_out);

/* Cache Management API */
bool dns_cache_lookup(const char* domain, uint8_t ip_out[4]);
void dns_cache_insert(const char* domain, const uint8_t ip[4], uint32_t ttl_sec, bool is_negative);
void dns_cache_flush(void);
void dns_cache_print(void);

/* Diagnostic Utility */
int  dns64_nslookup(const char* args);

/* Statistics & Self-Test */
void dns64_get_stats(dns_stats_t* out_stats);
void dns64_print_stats(void);
void dns64_test(void);

#endif /* ELSEA_X86_64_DNS64_H */

