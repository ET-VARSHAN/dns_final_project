/* ============================================================================
 *  MODULE 3: HASH TABLE MODULE
 *  File: hash_table.h
 *
 *  The authoritative "zone database": a dynamically resizing hash table
 *  that maps domain names (string keys) to DNSRecord values with O(1)
 *  amortized insert/lookup/delete.
 *
 *  THREAD SAFETY: ht_insert(), ht_lookup(), and ht_delete() are internally
 *  synchronized with a process-wide recursive mutex (see hash_table.c), so
 *  multiple threads may call them concurrently on the same HashTable
 *  without external locking - see resolver.c's run_concurrent_benchmark()
 *  for an example of several worker threads sharing one table safely.
 * ==========================================================================*/

#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include "dns_types.h"

/* Node in the chained hash table (see collision_handling.h for how
 * collisions within these chains are analyzed/reported).                  */
typedef struct HashNode {
    char key[MAX_DOMAIN_LEN];
    DNSRecord record;
    struct HashNode *next;
} HashNode;

typedef struct HashTable {
    HashNode **buckets;
    int capacity;
    int count;              /* number of stored records                */
    long total_collisions;  /* cumulative collisions since creation    */
    long total_insertions;
    long total_lookups;
    long lookup_probes;     /* total nodes visited across all lookups  */
} HashTable;

/* Hashing */
unsigned long djb2_hash(const char *str);
unsigned long fnv1a_hash(const char *str);
int hash_to_index(const char *key, int capacity);

/* Lifecycle */
HashTable *ht_create(int capacity);
void       ht_free(HashTable *ht);

/* Core operations. ht_insert takes HashTable** because an internal resize
 * may replace the underlying table object; every caller must propagate a
 * pointer-to-pointer up the chain so nobody is left holding a pointer to
 * freed memory after a resize event.                                      */
int ht_insert(HashTable **ht_ptr, const char *domain, DNSRecord record, int allow_resize);
DNSRecord *ht_lookup(HashTable *ht, const char *domain, int *probes_out);
int ht_delete(HashTable *ht, const char *domain);
void ht_resize(HashTable **ht_ptr, int new_capacity);

#endif /* HASH_TABLE_H */
