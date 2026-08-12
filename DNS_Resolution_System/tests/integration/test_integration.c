/* ============================================================================
 *  MODULE 8: TESTING & VALIDATION MODULE
 *  File: test_integration.c
 *
 *  Integration tests, as distinct from the unit tests in test_dns.c:
 *  test_dns.c exercises ONE module's internals at a time (with the module
 *  isolated from the rest of the system). This file instead drives the
 *  real, public entry points of Module 10 (resolver.c) and Module 11
 *  (concurrency.c) exactly as main.c does, so each test exercises several
 *  modules wired together the same way the shipped program does:
 *
 *    IT-1  resolver + hash table + cache     (cache-miss -> resolve ->
 *                                              cache-insert -> cache-hit)
 *    IT-2  hash table + file storage          (save -> fresh table -> load)
 *    IT-3  resolver + hash table + collision  (bulk generate -> forces a
 *          handling                            resize -> health check)
 *    IT-4  dns_types + hash table + resolver  (CNAME chain resolution)
 *    IT-5  concurrency + hash table + cache   (multi-threaded benchmark
 *                                               run against a live table)
 *
 *  Build (from the project root, alongside the Makefile):
 *      gcc -O0 -g -Wall -Wextra -Iinclude -pthread -o test_integration \
 *          test_integration.c \
 *          src/dns_types.c src/hash_table.c src/dns_cache.c \
 *          src/collision_handling.c src/logger.c src/resolver.c \
 *          src/file_storage.c src/concurrency.c \
 *          -lcunit -lpthread
 *
 *  Run:
 *      ./test_integration
 * ==========================================================================*/

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <CUnit/Basic.h>

#include "include/dns_types.h"
#include "include/hash_table.h"
#include "include/dns_cache.h"
#include "include/collision_handling.h"
#include "include/file_storage.h"
#include "include/resolver.h"
#include "include/concurrency.h"
#include "include/logger.h"

#define IT_TEMP_ZONE_FILE "test_integration_zone.csv"

/* -------------------------------------------------------------------------
 *  IT-1: Full resolution flow
 *  resolver.c (resolve_domain) + hash_table.c (ht_lookup) +
 *  dns_cache.c (cache_get/cache_put) working together, exactly as the
 *  console menu's option 1 does.
 * ---------------------------------------------------------------------- */
static void test_it_resolve_flow(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSCache *cache = cache_create(CACHE_CAPACITY);

    DNSRecord rec = make_record(REC_A, 120, "203.0.113.10", NULL, NULL, NULL);
    ht_insert(&ht, "integration-test.example", rec, 1);

    /* First resolution: must be a cache MISS that falls through to the
     * authoritative table, and must populate the cache as a side effect. */
    CU_ASSERT_PTR_NULL(cache_get(cache, "integration-test.example"));
    resolve_domain(&ht, cache, "integration-test.example", 0);
    DNSRecord *cached_after_first = cache_get(cache, "integration-test.example");
    CU_ASSERT_PTR_NOT_NULL(cached_after_first);
    if (cached_after_first) CU_ASSERT_STRING_EQUAL(cached_after_first->ips[0], "203.0.113.10");

    /* Second resolution of the same domain: resolve_domain() itself should
     * now find it via cache_get() internally without needing another
     * ht_lookup() - we can't observe that directly (resolve_domain is
     * void), but we CAN confirm the record is still correct and the
     * hash table's lookup counters did not need to move again by reading
     * total_lookups before/after a call that must be served from cache.  */
    long lookups_before = ht->total_lookups;
    resolve_domain(&ht, cache, "integration-test.example", 0);
    CU_ASSERT_EQUAL(ht->total_lookups, lookups_before); /* cache hit: no ht_lookup() call */

    /* An unseeded domain must come back NXDOMAIN (no crash, no cache entry) */
    resolve_domain(&ht, cache, "does-not-exist.example", 0);
    CU_ASSERT_PTR_NULL(cache_get(cache, "does-not-exist.example"));

    cache_free(cache);
    ht_free(ht);
}

/* -------------------------------------------------------------------------
 *  IT-2: Persistence round-trip
 *  hash_table.c + file_storage.c: records survive a save -> fresh table ->
 *  load cycle intact, exactly as console menu options 13/14 do.
 * ---------------------------------------------------------------------- */
static void test_it_persistence_roundtrip(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    ht_insert(&ht, "persist-a.example", make_record(REC_A, 60, "192.0.2.1", NULL, NULL, NULL), 1);
    ht_insert(&ht, "persist-b.example", make_record(REC_AAAA, 60, "2001:db8::1", NULL, NULL, NULL), 1);
    ht_insert(&ht, "persist-c.example", make_record(REC_MX, 60, "mail.persist-c.example", NULL, NULL, NULL), 1);

    int written = file_storage_save(ht, IT_TEMP_ZONE_FILE);
    CU_ASSERT_EQUAL(written, 3);

    HashTable *fresh = ht_create(INITIAL_TABLE_SIZE);
    int loaded = file_storage_load(&fresh, IT_TEMP_ZONE_FILE);
    CU_ASSERT_EQUAL(loaded, 3);

    DNSRecord *a = ht_lookup(fresh, "persist-a.example", NULL);
    CU_ASSERT_PTR_NOT_NULL(a);
    if (a) CU_ASSERT_STRING_EQUAL(a->ips[0], "192.0.2.1");

    DNSRecord *b = ht_lookup(fresh, "persist-b.example", NULL);
    CU_ASSERT_PTR_NOT_NULL(b);
    if (b) CU_ASSERT_EQUAL(b->type, REC_AAAA);

    ht_free(ht);
    ht_free(fresh);
    remove(IT_TEMP_ZONE_FILE);
}

/* -------------------------------------------------------------------------
 *  IT-3: Bulk generation forces a resize, and collision diagnostics stay
 *  healthy afterwards.
 *  resolver.c (bulk_generate_records) + hash_table.c (ht_resize) +
 *  collision_handling.c (collision_health_check).
 * ---------------------------------------------------------------------- */
static void test_it_bulk_resize_collision_health(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    int capacity_before = ht->capacity;

    bulk_generate_records(&ht, 500);

    CU_ASSERT_EQUAL(ht->count, 500);
    CU_ASSERT_TRUE(ht->capacity > capacity_before);   /* proves a resize ran   */
    CU_ASSERT_TRUE(collision_health_check(ht));       /* chaining stayed sane  */
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "host0.loadtest.net", NULL));
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "host499.loadtest.net", NULL));

    ht_free(ht);
}

/* -------------------------------------------------------------------------
 *  IT-4: CNAME chain resolution
 *  dns_types.c (make_record) + hash_table.c + resolver.c working together
 *  to follow an alias to its target and cache the RESOLVED record under
 *  the ALIAS name, exactly as a real resolver would.
 * ---------------------------------------------------------------------- */
static void test_it_cname_chain(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSCache *cache = cache_create(CACHE_CAPACITY);

    ht_insert(&ht, "target.example", make_record(REC_A, 300, "198.51.100.7", NULL, NULL, NULL), 1);
    ht_insert(&ht, "alias.example", make_record(REC_CNAME, 300, "target.example", NULL, NULL, NULL), 1);

    resolve_domain(&ht, cache, "alias.example", 0);

    DNSRecord *cached = cache_get(cache, "alias.example");
    CU_ASSERT_PTR_NOT_NULL(cached);
    if (cached) {
        CU_ASSERT_EQUAL(cached->type, REC_A);              /* chain followed to the A record */
        CU_ASSERT_STRING_EQUAL(cached->ips[0], "198.51.100.7");
    }

    cache_free(cache);
    ht_free(ht);
}

/* -------------------------------------------------------------------------
 *  IT-5: Concurrent benchmark integration
 *  concurrency.c (run_concurrent_benchmark) + hash_table.c + dns_cache.c:
 *  a full multi-threaded pass against a live, populated table/cache pair,
 *  exactly as console menu option 16 does. Verified via side effects
 *  (cache is populated, no crash/hang) since the function itself is void.
 * ---------------------------------------------------------------------- */
static void test_it_concurrent_benchmark(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSCache *cache = cache_create(CACHE_CAPACITY);

    bulk_generate_records(&ht, 200);
    CU_ASSERT_EQUAL(cache->size, 0);

    run_concurrent_benchmark(ht, cache, 4, 300);

    /* The benchmark's cache_get()/cache_put() traffic must have left the
     * cache populated (bounded by its fixed capacity) and the table
     * untouched in size (read-only benchmark).                          */
    CU_ASSERT_TRUE(cache->size > 0);
    CU_ASSERT_TRUE(cache->size <= cache->capacity);
    CU_ASSERT_EQUAL(ht->count, 200);

    cache_free(cache);
    ht_free(ht);
}

/* -------------------------------------------------------------------------
 *  Registration / driver
 * ---------------------------------------------------------------------- */

int main(void) {
    if (CUE_SUCCESS != CU_initialize_registry())
        return CU_get_error();

    CU_pSuite suite = CU_add_suite("IntegrationTests", NULL, NULL);
    if (!suite) {
        CU_cleanup_registry();
        return CU_get_error();
    }

    CU_add_test(suite, "IT-1 resolve flow (resolver+hashtable+cache)", test_it_resolve_flow);
    CU_add_test(suite, "IT-2 persistence round-trip (hashtable+filestorage)", test_it_persistence_roundtrip);
    CU_add_test(suite, "IT-3 bulk generate -> resize -> collision health", test_it_bulk_resize_collision_health);
    CU_add_test(suite, "IT-4 CNAME chain resolution", test_it_cname_chain);
    CU_add_test(suite, "IT-5 concurrent benchmark (concurrency+hashtable+cache)", test_it_concurrent_benchmark);

    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();

    unsigned int failed = CU_get_number_of_tests_failed();
    CU_cleanup_registry();
    return (failed == 0) ? 0 : 1;
}
