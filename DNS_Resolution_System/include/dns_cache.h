/* ============================================================================
 *  MODULE 5: DNS CACHE MODULE
 *  File: dns_cache.h
 *
 *  A small resolver-style cache in front of the authoritative hash table
 *  (Module 3). Combines TTL-based expiry with LRU eviction, exactly how a
 *  real recursive resolver / browser DNS cache behaves.
 *
 *  THREAD SAFETY: cache_put(), cache_get(), cache_purge_expired(), and
 *  cache_print() are internally synchronized with a process-wide mutex
 *  (see dns_cache.c), so multiple threads may share one DNSCache safely.
 * ==========================================================================*/

#ifndef DNS_CACHE_H
#define DNS_CACHE_H

#include <time.h>
#include "dns_types.h"

#define CACHE_HASH_BUCKETS (CACHE_CAPACITY * 2)

typedef struct CacheNode {
    char domain[MAX_DOMAIN_LEN];
    DNSRecord record;
    time_t inserted_at;
    unsigned int ttl;
    struct CacheNode *prev, *next;        /* LRU list links           */
    struct CacheNode *hash_next;          /* cache hash bucket chain  */
} CacheNode;

typedef struct DNSCache {
    CacheNode *hash_buckets[CACHE_HASH_BUCKETS];
    CacheNode *lru_head;   /* most recently used   */
    CacheNode *lru_tail;   /* least recently used  */
    int size;
    int capacity;
    long hits;
    long misses;
    long evictions;
    long expirations;
} DNSCache;

DNSCache *cache_create(int capacity);
void      cache_free(DNSCache *c);

void       cache_put(DNSCache *c, const char *domain, DNSRecord record, unsigned int ttl);
DNSRecord *cache_get(DNSCache *c, const char *domain);
void       cache_purge_expired(DNSCache *c);
void       cache_print(DNSCache *c);

#endif /* DNS_CACHE_H */
