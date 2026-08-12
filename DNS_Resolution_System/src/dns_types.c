/* ============================================================================
 *  MODULE 2: DNS RECORD MANAGEMENT MODULE
 *  File: dns_types.c
 *
 *  Implements record-type parsing/formatting, DNSRecord construction, the
 *  CDN-style round-robin IP selector, and small shared string/time helpers
 *  used by every other module in the project.
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "../include/dns_types.h"

/* -------------------------- RECORD TYPE HELPERS -------------------------- */

const char *record_type_name(RecordType t) {
    switch (t) {
        case REC_A:       return "A";
        case REC_AAAA:    return "AAAA";
        case REC_CNAME:   return "CNAME";
        case REC_MX:      return "MX";
        case REC_NS:      return "NS";
        case REC_TXT:     return "TXT";
        case REC_UNKNOWN: return "UNKNOWN";
        default:          return "UNKNOWN";
    }
}

RecordType parse_record_type(const char *s) {
    char buf[MAX_RECORD_TYPE_LEN];
    strncpy(buf, s, MAX_RECORD_TYPE_LEN - 1);
    buf[MAX_RECORD_TYPE_LEN - 1] = '\0';
    for (char *p = buf; *p; p++) *p = (char)toupper((unsigned char)*p);

    if (strcmp(buf, "A") == 0)     return REC_A;
    if (strcmp(buf, "AAAA") == 0)  return REC_AAAA;
    if (strcmp(buf, "CNAME") == 0) return REC_CNAME;
    if (strcmp(buf, "MX") == 0)    return REC_MX;
    if (strcmp(buf, "NS") == 0)    return REC_NS;
    if (strcmp(buf, "TXT") == 0)   return REC_TXT;
    return REC_UNKNOWN;
}

/* ------------------------------ RECORD BUILD ------------------------------ */

DNSRecord make_record(RecordType type, unsigned int ttl,
                       const char *ip1, const char *ip2,
                       const char *ip3, const char *ip4) {
    DNSRecord r;
    memset(&r, 0, sizeof(DNSRecord));
    r.type = type;
    r.ttl = ttl;
    r.ip_count = 0;
    r.next_rr_index = 0;

    const char *ips[MAX_IPS_PER_DOMAIN] = { ip1, ip2, ip3, ip4 };
    for (int i = 0; i < MAX_IPS_PER_DOMAIN; i++) {
        if (ips[i] && strlen(ips[i]) > 0) {
            strncpy(r.ips[r.ip_count], ips[i], MAX_IP_LEN - 1);
            r.ip_count++;
        }
    }
    return r;
}

/* Round-robin CDN-style IP selection - each successive resolution for the
 * same multi-IP domain returns the next address in rotation, mimicking how
 * CDNs load-balance traffic across edge nodes.                             */
const char *record_next_ip(DNSRecord *record) {
    if (record->ip_count == 0) return "N/A";
    const char *ip = record->ips[record->next_rr_index];
    record->next_rr_index = (record->next_rr_index + 1) % record->ip_count;
    return ip;
}

/* --------------------------------- UTILS ---------------------------------- */

void to_lowercase(char *s) {
    for (; *s; ++s) *s = (char)tolower((unsigned char)*s);
}

static void trim_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ')) {
        s[--len] = '\0';
    }
}

void safe_read_line(char *buf, int max_len) {
    if (fgets(buf, max_len, stdin) == NULL) {
        buf[0] = '\0';
        return;
    }
    trim_newline(buf);
}

double elapsed_ms_between(struct timespec start, struct timespec end) {
    double s = (double)(end.tv_sec - start.tv_sec) * 1000.0;
    double n = (double)(end.tv_nsec - start.tv_nsec) / 1e6;
    return s + n;
}
