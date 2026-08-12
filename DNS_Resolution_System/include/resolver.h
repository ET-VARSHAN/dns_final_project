/* ============================================================================
 *  MODULE 10: DEPLOYMENT & PROJECT CLOSURE MODULE
 *  File: resolver.h
 *
 *  This is the final integration layer that wires Modules 2-8 together
 *  into one working system: it performs the actual cache-then-authoritative
 *  domain resolution, simulates a recursive walk across upstream servers
 *  (BIND / Google DNS / Cloudflare DNS), seeds/generates demo data, and
 *  runs the performance benchmark used to demonstrate O(1) lookups.
 * ==========================================================================*/

#ifndef RESOLVER_H
#define RESOLVER_H

#include "hash_table.h"
#include "dns_cache.h"

/* Resolves 'domain_in' using the cache first, then the authoritative
 * table, simulating a recursive walk on a miss. Prints the outcome.       */
void resolve_domain(HashTable **ht, DNSCache *cache, const char *domain_in, int verbose);

/* Loads a fixed set of real-world-style demo records into the table.      */
void seed_records(HashTable **ht);

/* Generates 'count' synthetic records to stress-test the hash table.      */
void bulk_generate_records(HashTable **ht, int count);

/* Resolves a fixed sequence of demo domains back-to-back, illustrating
 * cache hits, CNAME chains, CDN round-robin, and NXDOMAIN handling.       */
void batch_resolve_demo(HashTable **ht, DNSCache *cache);

/* Runs 'n' randomized lookups against existing keys and reports timing.   */
void run_benchmark(HashTable *ht, int n);

/* NOTE: the multi-threaded concurrent benchmark (run_concurrent_benchmark)
 * has moved to Module 11 - see include/concurrency.h - so that the
 * pthread-based worker/benchmark logic stays cleanly separated from this
 * module's single-threaded resolution logic.                             */

#endif /* RESOLVER_H */
