/* ============================================================================
 *  MODULE 2: DNS RECORD MANAGEMENT MODULE
 *  File: dns_types.h
 *
 *  Defines the core domain model used across the whole project: record
 *  types (A, AAAA, CNAME, MX, NS, TXT), the DNSRecord structure itself,
 *  and the shared constants every other module builds on top of.
 * ==========================================================================*/

#ifndef DNS_TYPES_H
#define DNS_TYPES_H

#include <time.h>

/* ---------------------------- CONFIGURATION ---------------------------- */

#define INITIAL_TABLE_SIZE      16      /* Must be power of 2 for fast mod  */
#define MAX_LOAD_FACTOR         0.75    /* Trigger resize above this        */
#define MAX_DOMAIN_LEN          128
#define MAX_IP_LEN              46      /* enough for IPv6                  */
#define MAX_RECORD_TYPE_LEN     8
#define MAX_IPS_PER_DOMAIN      4       /* simulate CDN multi-IP records    */
#define DEFAULT_TTL_SECONDS      30
#define CACHE_CAPACITY           8      /* small, forces LRU eviction demo  */
#define BENCHMARK_DEFAULT_N   20000
#define DEFAULT_THREAD_COUNT      4    /* worker threads for the concurrent benchmark */
#define MAX_THREAD_COUNT         32    /* sanity cap on user-requested thread count    */
#define ZONE_FILE_DEFAULT       "zone_data.csv"
#define LOG_FILE_DEFAULT        "dns_system.log"

/* External, editable data files (Data Separation - kept out of source so
 * they can be inspected/edited/presented without touching any C code).   */
#define SEED_DATA_FILE           "data/ip_records.txt"
#define UPSTREAM_DATA_FILE       "data/upstream_servers.txt"
#define MAX_UPSTREAM_SERVERS     16

/* ------------------------------ RECORD TYPE ----------------------------- */

typedef enum {
    REC_A,
    REC_AAAA,
    REC_CNAME,
    REC_MX,
    REC_NS,
    REC_TXT,
    REC_UNKNOWN
} RecordType;

const char *record_type_name(RecordType t);
RecordType  parse_record_type(const char *s);

/* --------------------------------- RECORD -------------------------------- */

/* A single DNS resource record - the "value" side of the hash map */
typedef struct DNSRecord {
    char domain[MAX_DOMAIN_LEN];
    RecordType type;
    char ips[MAX_IPS_PER_DOMAIN][MAX_IP_LEN];
    int  ip_count;
    unsigned int ttl;          /* seconds a resolver may cache this record */
    int  next_rr_index;        /* round-robin pointer for CDN style lookup */
} DNSRecord;

DNSRecord   make_record(RecordType type, unsigned int ttl,
                         const char *ip1, const char *ip2,
                         const char *ip3, const char *ip4);
const char *record_next_ip(DNSRecord *record);

/* ------------------------------ SMALL UTILS ------------------------------ */

void to_lowercase(char *s);
void trim_newline(char *s);
void safe_read_line(char *buf, int max_len);
double elapsed_ms_between(struct timespec start, struct timespec end);

#endif /* DNS_TYPES_H */
