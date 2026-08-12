/* ============================================================================
 *  MODULE 3: HASH TABLE MODULE
 *  File: hash_table.c
 *
 *  Implements the djb2/FNV-1a hashing, dynamic table creation, insert with
 *  auto-resize, O(1) amortized lookup, and delete. Collision *reporting*
 *  lives in Module 4 (collision_handling.c) - this file only owns the
 *  mechanics of storing and retrieving records.
 * ==========================================================================*/

/* Needed so glibc exposes PTHREAD_MUTEX_RECURSIVE and pthread_mutexattr_settype()
 * even when compiling in strict ISO mode (-std=c11 without GNU extensions). */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "../include/hash_table.h"
#include "../include/logger.h"

/* ------------------------------ THREAD SAFETY ------------------------------
 *
 *  A single process-wide RECURSIVE mutex guards every HashTable instance.
 *  It must be recursive because ht_insert() can internally call ht_resize(),
 *  which itself calls ht_insert() again (on the *new* table) while
 *  rehashing every existing node - a non-recursive mutex would deadlock
 *  the very thread that already holds the lock.
 *
 *  A single global lock (rather than one mutex per HashTable) keeps the
 *  design simple and avoids a mutex-lifetime problem: ht_resize() frees the
 *  old HashTable object and replaces it with a new one, so a mutex embedded
 *  inside the struct itself would be destroyed out from under a caller
 *  still holding it. Since this project only ever has one authoritative
 *  zone table live at a time, a single global lock introduces no real
 *  contention beyond what genuine correctness requires.
 * ---------------------------------------------------------------------------*/

static pthread_mutex_t g_ht_mutex;
static pthread_once_t  g_ht_mutex_once = PTHREAD_ONCE_INIT;

static void ht_mutex_init(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_ht_mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}

static void ht_lock(void) {
    pthread_once(&g_ht_mutex_once, ht_mutex_init);
    pthread_mutex_lock(&g_ht_mutex);
}

static void ht_unlock(void) {
    pthread_mutex_unlock(&g_ht_mutex);
}

/* ------------------------------- HASHING ---------------------------------- */

/* Primary hash: djb2 - fast, well distributed for short ASCII strings such
 * as domain names.                                                        */
unsigned long djb2_hash(const char *str) {
    unsigned long hash = 5381;
    int c;
    while ((c = (unsigned char)*str++)) {
        hash = ((hash << 5) + hash) + (unsigned long)c; /* hash * 33 + c */
    }
    return hash;
}

/* Secondary hash: FNV-1a - used for diagnostics / distribution comparison
 * in the statistics screen, demonstrating hash quality.                   */
unsigned long fnv1a_hash(const char *str) {
    unsigned long hash = 2166136261UL;
    int c;
    while ((c = (unsigned char)*str++)) {
        hash ^= (unsigned long)c;
        hash *= 16777619UL;
    }
    return hash;
}

static int hash_to_index(const char *key, int capacity) {
    unsigned long h = djb2_hash(key);
    return (int)(h & (unsigned long)(capacity - 1)); /* capacity is pow2 */
}

/* --------------------------- CREATE / DESTROY ------------------------------ */

HashTable *ht_create(int capacity) {
    HashTable *ht = (HashTable *)malloc(sizeof(HashTable));
    if (!ht) { fprintf(stderr, "FATAL: out of memory creating table\n"); exit(1); }
    ht->buckets = (HashNode **)calloc((size_t)capacity, sizeof(HashNode *));
    if (!ht->buckets) { fprintf(stderr, "FATAL: out of memory creating buckets\n"); exit(1); }
    ht->capacity = capacity;
    ht->count = 0;
    ht->total_collisions = 0;
    ht->total_insertions = 0;
    ht->total_lookups = 0;
    ht->lookup_probes = 0;
    return ht;
}

void ht_free(HashTable *ht) {
    if (!ht) return;
    for (int i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            HashNode *tmp = node;
            node = node->next;
            free(tmp);
        }
    }
    free(ht->buckets);
    free(ht);
}

/* ------------------------------- INSERT ------------------------------------
 *
 *  NOTE: takes HashTable** (pointer to the caller's table pointer) because
 *  a resize may replace the underlying HashTable object entirely (the old
 *  one is freed and a new, larger one takes its place). Every caller up
 *  the chain must therefore also hold/propagate a pointer-to-pointer, or
 *  the caller would be left holding a dangling pointer to freed memory
 *  after a resize - a classic use-after-free bug this design avoids.
 * ---------------------------------------------------------------------------*/

int ht_insert(HashTable **ht_ptr, const char *domain, DNSRecord record, int allow_resize) {
    if (!ht_ptr || !*ht_ptr || !domain) return 0;

    ht_lock();
    HashTable *ht = *ht_ptr;

    char key[MAX_DOMAIN_LEN];
    strncpy(key, domain, MAX_DOMAIN_LEN - 1);
    key[MAX_DOMAIN_LEN - 1] = '\0';
    to_lowercase(key);

    int idx = hash_to_index(key, ht->capacity);

    /* Check whether the key already exists -> update in place */
    HashNode *cur = ht->buckets[idx];
    while (cur) {
        if (strcmp(cur->key, key) == 0) {
            cur->record = record;
            memcpy(cur->record.domain, key, MAX_DOMAIN_LEN - 1);
            cur->record.domain[MAX_DOMAIN_LEN - 1] = '\0';
            log_message(LOG_DEBUG, "Updated existing record for '%s'", key);
            ht_unlock();
            return 1; /* updated existing record */
        }
        cur = cur->next;
    }

    /* Not found -> create a new node and chain it at the bucket head */
    HashNode *node = (HashNode *)malloc(sizeof(HashNode));
    if (!node) { fprintf(stderr, "FATAL: out of memory inserting node\n"); exit(1); }
    strncpy(node->key, key, MAX_DOMAIN_LEN - 1);
    node->key[MAX_DOMAIN_LEN - 1] = '\0';
    node->record = record;
    memcpy(node->record.domain, key, MAX_DOMAIN_LEN - 1);
    node->record.domain[MAX_DOMAIN_LEN - 1] = '\0';

    if (ht->buckets[idx] != NULL) {
        ht->total_collisions++;      /* bucket already occupied -> collision */
        log_message(LOG_DEBUG, "Collision at bucket %d while inserting '%s'", idx, key);
    }
    node->next = ht->buckets[idx];
    ht->buckets[idx] = node;

    ht->count++;
    ht->total_insertions++;
    log_message(LOG_INFO, "Inserted record '%s' (type=%s)", key, record_type_name(record.type));

    if (allow_resize) {
        double load_factor = (double)ht->count / (double)ht->capacity;
        if (load_factor > MAX_LOAD_FACTOR) {
            ht_resize(ht_ptr, ht->capacity * 2);
        }
    }
    ht_unlock();
    return 1;
}

/* ------------------------------- RESIZE ------------------------------------
 *  PRECONDITION: must only be called while the caller already holds
 *  g_ht_mutex (currently true of its one call site inside ht_insert()).
 *  Because the mutex is recursive, the nested ht_insert() calls used to
 *  rehash every node below are safe and will not deadlock.
 * ---------------------------------------------------------------------------*/

static void ht_resize(HashTable **ht_ptr, int new_capacity) {
    HashTable *old_ht = *ht_ptr;
    if (new_capacity < INITIAL_TABLE_SIZE) new_capacity = INITIAL_TABLE_SIZE;

    printf("   [SYSTEM] Load factor threshold crossed -> rehashing table "
           "(%d -> %d buckets)...\n", old_ht->capacity, new_capacity);
    log_message(LOG_WARN, "Rehashing table: %d -> %d buckets", old_ht->capacity, new_capacity);

    HashTable *new_ht = ht_create(new_capacity);

    for (int i = 0; i < old_ht->capacity; i++) {
        HashNode *node = old_ht->buckets[i];
        while (node) {
            HashNode *next = node->next;
            /* Re-insert into the new table without triggering nested resize */
            ht_insert(&new_ht, node->key, node->record, 0);
            free(node);
            node = next;
        }
    }

    /* Preserve cumulative stats across the resize event */
    new_ht->total_insertions = old_ht->total_insertions;
    new_ht->total_lookups    = old_ht->total_lookups;
    new_ht->lookup_probes    = old_ht->lookup_probes;

    free(old_ht->buckets);
    free(old_ht);
    *ht_ptr = new_ht;
}

/* ------------------------------- LOOKUP ------------------------------------ */

DNSRecord *ht_lookup(HashTable *ht, const char *domain, int *probes_out) {
    char key[MAX_DOMAIN_LEN];
    strncpy(key, domain, MAX_DOMAIN_LEN - 1);
    key[MAX_DOMAIN_LEN - 1] = '\0';
    to_lowercase(key);

    ht_lock();
    int idx = hash_to_index(key, ht->capacity);
    HashNode *cur = ht->buckets[idx];
    int probes = 0;

    ht->total_lookups++;
    while (cur) {
        probes++;
        if (strcmp(cur->key, key) == 0) {
            ht->lookup_probes += probes;
            if (probes_out) *probes_out = probes;
            ht_unlock();
            return &cur->record;
        }
        cur = cur->next;
    }
    ht->lookup_probes += probes;
    if (probes_out) *probes_out = probes;
    ht_unlock();
    return NULL;
}

/* ------------------------------- DELETE ------------------------------------ */

int ht_delete(HashTable *ht, const char *domain) {
    char key[MAX_DOMAIN_LEN];
    strncpy(key, domain, MAX_DOMAIN_LEN - 1);
    key[MAX_DOMAIN_LEN - 1] = '\0';
    to_lowercase(key);

    ht_lock();
    int idx = hash_to_index(key, ht->capacity);
    HashNode *cur = ht->buckets[idx];
    HashNode *prev = NULL;

    while (cur) {
        if (strcmp(cur->key, key) == 0) {
            if (prev) prev->next = cur->next;
            else ht->buckets[idx] = cur->next;
            free(cur);
            ht->count--;
            log_message(LOG_INFO, "Deleted record '%s'", key);
            ht_unlock();
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    ht_unlock();
    return 0;
}
