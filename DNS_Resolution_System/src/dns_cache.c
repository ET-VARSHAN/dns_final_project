/* ============================================================================
 *  MODULE 5: DNS CACHE MODULE
 *  File: dns_cache.c
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "../include/dns_cache.h"
#include "../include/hash_table.h"   /* for djb2_hash */
#include "../include/logger.h"

/* ------------------------------ THREAD SAFETY ------------------------------
 *  A single process-wide mutex guards every DNSCache instance. Unlike the
 *  hash table, none of the cache's public functions call back into each
 *  other, so a plain (non-recursive) mutex is sufficient here.
 * ---------------------------------------------------------------------------*/
static pthread_mutex_t g_cache_mutex = PTHREAD_MUTEX_INITIALIZER;

/* --------------------------- CREATE / DESTROY ------------------------------ */

DNSCache *cache_create(int capacity) {
    DNSCache *c = (DNSCache *)malloc(sizeof(DNSCache));
    if (!c) { fprintf(stderr, "FATAL: out of memory creating cache\n"); exit(1); }
    for (int i = 0; i < CACHE_HASH_BUCKETS; i++) c->hash_buckets[i] = NULL;
    c->lru_head = c->lru_tail = NULL;
    c->size = 0;
    c->capacity = capacity;
    c->hits = c->misses = c->evictions = c->expirations = 0;
    return c;
}

void cache_free(DNSCache *c) {
    CacheNode *node = c->lru_head;
    while (node) {
        CacheNode *next = node->next;
        free(node);
        node = next;
    }
    free(c);
}

/* ------------------------------ INTERNAL HELPERS --------------------------- */

static int cache_hash_index(const char *key) {
    return (int)(djb2_hash(key) % (unsigned long)CACHE_HASH_BUCKETS);
}

static void cache_hash_remove(DNSCache *c, CacheNode *target) {
    int idx = cache_hash_index(target->domain);
    CacheNode *cur = c->hash_buckets[idx];
    CacheNode *prev = NULL;
    while (cur) {
        if (cur == target) {
            if (prev) prev->hash_next = cur->hash_next;
            else c->hash_buckets[idx] = cur->hash_next;
            return;
        }
        prev = cur;
        cur = cur->hash_next;
    }
}

static void lru_detach(DNSCache *c, CacheNode *node) {
    if (node->prev) node->prev->next = node->next;
    else c->lru_head = node->next;
    if (node->next) node->next->prev = node->prev;
    else c->lru_tail = node->prev;
    node->prev = node->next = NULL;
}

static void lru_push_front(DNSCache *c, CacheNode *node) {
    node->prev = NULL;
    node->next = c->lru_head;
    if (c->lru_head) c->lru_head->prev = node;
    c->lru_head = node;
    if (!c->lru_tail) c->lru_tail = node;
}

static void cache_free_node(DNSCache *c, CacheNode *node) {
    cache_hash_remove(c, node);
    lru_detach(c, node);
    free(node);
    c->size--;
}

static void cache_evict_lru(DNSCache *c) {
    if (!c->lru_tail) return;
    CacheNode *victim = c->lru_tail;
    log_message(LOG_INFO, "Evicting LRU cache entry '%s'", victim->domain);
    cache_free_node(c, victim);
    c->evictions++;
}

static int cache_is_expired(CacheNode *node, time_t now) {
    return (now - node->inserted_at) >= (time_t)node->ttl;
}

/* --------------------------------- PUT ------------------------------------- */

void cache_put(DNSCache *c, const char *domain, DNSRecord record, unsigned int ttl) {
    pthread_mutex_lock(&g_cache_mutex);
    int idx = cache_hash_index(domain);
    CacheNode *cur = c->hash_buckets[idx];
    while (cur) {
        if (strcmp(cur->domain, domain) == 0) {
            cur->record = record;
            cur->ttl = ttl;
            cur->inserted_at = time(NULL);
            lru_detach(c, cur);
            lru_push_front(c, cur);
            pthread_mutex_unlock(&g_cache_mutex);
            return;
        }
        cur = cur->hash_next;
    }

    if (c->size >= c->capacity) {
        cache_evict_lru(c);
    }

    CacheNode *node = (CacheNode *)malloc(sizeof(CacheNode));
    if (!node) { fprintf(stderr, "FATAL: out of memory creating cache node\n"); exit(1); }
    strncpy(node->domain, domain, MAX_DOMAIN_LEN - 1);
    node->domain[MAX_DOMAIN_LEN - 1] = '\0';
    node->record = record;
    node->ttl = ttl;
    node->inserted_at = time(NULL);
    node->prev = node->next = NULL;

    node->hash_next = c->hash_buckets[idx];
    c->hash_buckets[idx] = node;

    lru_push_front(c, node);
    c->size++;
    log_message(LOG_DEBUG, "Cached '%s' with TTL %us", domain, ttl);
    pthread_mutex_unlock(&g_cache_mutex);
}

/* --------------------------------- GET -------------------------------------
 * Returns pointer to record if present and not expired, else NULL.
 * A cache hit promotes the entry to the front of the LRU list.            */

DNSRecord *cache_get(DNSCache *c, const char *domain) {
    pthread_mutex_lock(&g_cache_mutex);
    int idx = cache_hash_index(domain);
    CacheNode *cur = c->hash_buckets[idx];
    time_t now = time(NULL);

    while (cur) {
        if (strcmp(cur->domain, domain) == 0) {
            if (cache_is_expired(cur, now)) {
                c->expirations++;
                log_message(LOG_DEBUG, "Cache entry '%s' expired", domain);
                cache_free_node(c, cur);
                c->misses++;
                pthread_mutex_unlock(&g_cache_mutex);
                return NULL;
            }
            lru_detach(c, cur);
            lru_push_front(c, cur);
            c->hits++;
            pthread_mutex_unlock(&g_cache_mutex);
            return &cur->record;
        }
        cur = cur->hash_next;
    }
    c->misses++;
    pthread_mutex_unlock(&g_cache_mutex);
    return NULL;
}

/* Periodic sweep to purge expired entries proactively (a real resolver
 * would run this on a timer / background thread).                         */
void cache_purge_expired(DNSCache *c) {
    pthread_mutex_lock(&g_cache_mutex);
    time_t now = time(NULL);
    CacheNode *node = c->lru_head;
    while (node) {
        CacheNode *next = node->next;
        if (cache_is_expired(node, now)) {
            c->expirations++;
            cache_free_node(c, node);
        }
        node = next;
    }
    log_message(LOG_INFO, "Cache purge complete");
    pthread_mutex_unlock(&g_cache_mutex);
}

void cache_print(DNSCache *c) {
    pthread_mutex_lock(&g_cache_mutex);
    time_t now = time(NULL);
    printf("\n------------------------- RESOLVER CACHE (LRU) -------------------------\n");
    printf("  %-28s %-6s %-8s %-8s\n", "Domain", "Type", "TTL(s)", "Age(s)");
    CacheNode *node = c->lru_head;
    if (!node) printf("  (cache is empty)\n");
    while (node) {
        long age = (long)(now - node->inserted_at);
        printf("  %-28s %-6s %-8u %-8ld %s\n",
               node->domain, record_type_name(node->record.type),
               node->ttl, age, cache_is_expired(node, now) ? "[EXPIRED]" : "");
        node = node->next;
    }
    printf("  Capacity: %d/%d | Hits: %ld | Misses: %ld | Evictions: %ld | "
           "Expired: %ld\n", c->size, c->capacity, c->hits, c->misses,
           c->evictions, c->expirations);
    double total = (double)(c->hits + c->misses);
    double ratio = total > 0 ? (100.0 * (double)c->hits / total) : 0.0;
    printf("  Cache hit ratio: %.2f%%\n", ratio);
    printf("-------------------------------------------------------------------------\n");
    pthread_mutex_unlock(&g_cache_mutex);
}
