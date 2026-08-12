/* ============================================================================
 *  MODULE 11: CONCURRENCY MODULE
 *  File: concurrency.h
 *
 *  Houses the project's multi-threaded functionality as its own module,
 *  kept deliberately separate from the single-threaded resolution logic
 *  in resolver.c (Module 10). This module does not implement its own
 *  locking - it is a *client* of the thread-safety already built into
 *  Module 3 (hash_table.c) and Module 5 (dns_cache.c); see the
 *  "THREAD SAFETY" notes in hash_table.h / dns_cache.h for the mutex
 *  design those modules use internally.
 * ==========================================================================*/

#ifndef CONCURRENCY_H
#define CONCURRENCY_H

#include "hash_table.h"
#include "dns_cache.h"

/* Multi-threaded, read-only benchmark: spawns 'num_threads' worker
 * threads that each perform 'lookups_per_thread' concurrent ht_lookup() /
 * cache_get() calls against the SAME shared table and cache, relying
 * entirely on the internal locking in hash_table.c / dns_cache.c for
 * correctness. Reports aggregate and per-thread throughput so the
 * benefit of concurrent access can be compared directly against the
 * single-threaded run_benchmark() in resolver.c.
 *
 * SCOPE NOTE: this demonstrates safe concurrent READS (plus cache
 * population via cache_put, itself internally locked). Concurrent
 * ht_delete() calls racing with in-flight reads are intentionally not
 * exercised by this benchmark - see the Quality Assurance & Test Report
 * for the documented rationale.                                          */
void run_concurrent_benchmark(HashTable *ht, DNSCache *cache,
                               int num_threads, int lookups_per_thread);

#endif /* CONCURRENCY_H */
