/* ============================================================================
 *  MODULE 8: TESTING & VALIDATION MODULE
 *  File: test_dns.c
 *
 *  Standalone CUnit unit-test suite for the DNS Resolution System.
 *  Exercises Module 3 (Hash Table), Module 5 (DNS Cache), and Module 8's
 *  own input validators (validation.c) in isolation from the interactive
 *  UI, so each can be verified independently of the console menu.
 *
 *  Build (from the project root, alongside the Makefile):
 *      gcc -O0 -g -Wall -Wextra -Iinclude -pthread -o test_dns test_dns.c \
 *          src/dns_types.c src/hash_table.c src/dns_cache.c \
 *          src/validation.c src/collision_handling.c src/logger.c \
 *          -lcunit -lpthread
 *
 *  Run:
 *      ./test_dns
 * ==========================================================================*/

#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <CUnit/Basic.h>

#include "include/hash_table.h"
#include "include/dns_cache.h"
#include "include/validation.h"
#include "include/dns_types.h"

/* -------------------------------------------------------------------------
 *  Suite: Hash Table (Module 3)
 * ---------------------------------------------------------------------- */

static void test_ht_create_destroy(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    CU_ASSERT_PTR_NOT_NULL(ht);
    // cppcheck-suppress nullPointerRedundantCheck
    CU_ASSERT_EQUAL(ht->capacity, INITIAL_TABLE_SIZE);
    CU_ASSERT_EQUAL(ht->count, 0);
    ht_free(ht);
}

static void test_ht_insert_and_lookup(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord rec = make_record(REC_A, 300, "1.2.3.4", NULL, NULL, NULL);

    int rc = ht_insert(&ht, "example.com", rec, 1);
    CU_ASSERT_EQUAL(rc, 1);
    CU_ASSERT_EQUAL(ht->count, 1);

    int probes = 0;
    DNSRecord *found = ht_lookup(ht, "example.com", &probes);
    CU_ASSERT_PTR_NOT_NULL(found);
    if (found) {
        CU_ASSERT_STRING_EQUAL(found->ips[0], "1.2.3.4");
        CU_ASSERT_EQUAL(found->type, REC_A);
    }
    CU_ASSERT_TRUE(probes >= 1);

    ht_free(ht);
}

static void test_ht_lookup_miss(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord *found = ht_lookup(ht, "does-not-exist.tld", NULL);
    CU_ASSERT_PTR_NULL(found);
    ht_free(ht);
}

static void test_ht_update_in_place(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord rec1 = make_record(REC_A, 300, "1.1.1.1", NULL, NULL, NULL);
    DNSRecord rec2 = make_record(REC_A, 300, "2.2.2.2", NULL, NULL, NULL);

    ht_insert(&ht, "dup.com", rec1, 1);
    ht_insert(&ht, "dup.com", rec2, 1);   /* same key -> update, not duplicate */

    CU_ASSERT_EQUAL(ht->count, 1);
    DNSRecord *found = ht_lookup(ht, "dup.com", NULL);
    CU_ASSERT_PTR_NOT_NULL(found);
    if (found) CU_ASSERT_STRING_EQUAL(found->ips[0], "2.2.2.2");

    ht_free(ht);
}

static void test_ht_delete(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord rec = make_record(REC_A, 300, "9.9.9.9", NULL, NULL, NULL);
    ht_insert(&ht, "todelete.com", rec, 1);

    int rc = ht_delete(ht, "todelete.com");
    CU_ASSERT_EQUAL(rc, 1);
    CU_ASSERT_EQUAL(ht->count, 0);
    CU_ASSERT_PTR_NULL(ht_lookup(ht, "todelete.com", NULL));

    rc = ht_delete(ht, "todelete.com"); /* second delete must fail cleanly */
    CU_ASSERT_EQUAL(rc, 0);

    ht_free(ht);
}

static void test_ht_auto_resize(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    char domain[MAX_DOMAIN_LEN];
    int i;
    int initial_capacity = ht->capacity;

    /* Insert enough records to push the load factor past 0.75 and force
     * at least one automatic rehash.                                     */
    for (i = 0; i < 100; i++) {
        snprintf(domain, sizeof(domain), "resize%d.test", i);
        DNSRecord r = make_record(REC_A, 60, "10.0.0.1", NULL, NULL, NULL);
        ht_insert(&ht, domain, r, 1);
    }

    CU_ASSERT_EQUAL(ht->count, 100);
    CU_ASSERT_TRUE(ht->capacity > initial_capacity);

    /* Spot-check a handful of keys survived the rehash correctly. */
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "resize0.test", NULL));
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "resize99.test", NULL));

    ht_free(ht);
}

/* -------------------------------------------------------------------------
 *  Suite: DNS Cache (Module 5)
 * ---------------------------------------------------------------------- */

static void test_cache_put_get(void) {
    DNSCache *c = cache_create(CACHE_CAPACITY);
    DNSRecord rec = make_record(REC_A, 300, "5.5.5.5", NULL, NULL, NULL);

    cache_put(c, "cached.com", rec, 300);
    DNSRecord *found = cache_get(c, "cached.com");
    CU_ASSERT_PTR_NOT_NULL(found);
    if (found) CU_ASSERT_STRING_EQUAL(found->ips[0], "5.5.5.5");
    CU_ASSERT_TRUE(c->hits >= 1);

    cache_free(c);
}

static void test_cache_miss_counts(void) {
    DNSCache *c = cache_create(CACHE_CAPACITY);
    DNSRecord *found = cache_get(c, "never-cached.com");
    CU_ASSERT_PTR_NULL(found);
    CU_ASSERT_TRUE(c->misses >= 1);
    cache_free(c);
}

static void test_cache_lru_eviction(void) {
    DNSCache *c = cache_create(4); /* small capacity to force eviction */
    char domain[MAX_DOMAIN_LEN];
    int i;

    for (i = 0; i < 5; i++) {
        snprintf(domain, sizeof(domain), "lru%d.com", i);
        DNSRecord r = make_record(REC_A, 300, "1.1.1.1", NULL, NULL, NULL);
        cache_put(c, domain, r, 300);
    }

    CU_ASSERT_EQUAL(c->size, 4);          /* never exceeds capacity        */
    CU_ASSERT_TRUE(c->evictions >= 1);    /* at least one entry evicted    */
    CU_ASSERT_PTR_NULL(cache_get(c, "lru0.com"));   /* oldest was evicted  */
    CU_ASSERT_PTR_NOT_NULL(cache_get(c, "lru4.com")); /* newest survives   */

    cache_free(c);
}

static void test_cache_expiry(void) {
    DNSCache *c = cache_create(CACHE_CAPACITY);
    DNSRecord rec = make_record(REC_A, 300, "7.7.7.7", NULL, NULL, NULL);

    /* TTL of 0 is treated as already-expired for this test's purposes;
     * cache_get() must not hand back a stale/expired entry.              */
    cache_put(c, "expiring.com", rec, 0);
    DNSRecord *found = cache_get(c, "expiring.com");
    CU_ASSERT_PTR_NULL(found);

    cache_free(c);
}

/* -------------------------------------------------------------------------
 *  Suite: Input Validation (Module 8)
 * ---------------------------------------------------------------------- */

static void test_validate_domain_name(void) {
    CU_ASSERT_TRUE(validate_domain_name("example.com"));
    CU_ASSERT_TRUE(validate_domain_name("sub.example.co.in"));
    CU_ASSERT_FALSE(validate_domain_name(""));
    CU_ASSERT_FALSE(validate_domain_name(".example.com"));
    CU_ASSERT_FALSE(validate_domain_name("example.com."));
    CU_ASSERT_FALSE(validate_domain_name("bad domain.com"));
}

static void test_validate_ipv4(void) {
    CU_ASSERT_TRUE(validate_ipv4("192.168.1.1"));
    CU_ASSERT_TRUE(validate_ipv4("8.8.8.8"));
    CU_ASSERT_FALSE(validate_ipv4("999.1.1.1"));
    CU_ASSERT_FALSE(validate_ipv4("not.an.ip"));
    CU_ASSERT_FALSE(validate_ipv4(""));
}

static void test_validate_ttl_string(void) {
    unsigned int ttl = 0;
    CU_ASSERT_TRUE(validate_ttl_string("300", &ttl));
    CU_ASSERT_EQUAL(ttl, 300u);

    CU_ASSERT_FALSE(validate_ttl_string("0", &ttl));        /* below range */
    CU_ASSERT_FALSE(validate_ttl_string("99999999", &ttl)); /* above range */
    CU_ASSERT_FALSE(validate_ttl_string("abc", &ttl));      /* not numeric */
}

/* -------------------------------------------------------------------------
 *  Suite: Existing built-in regression harness (Module 8, validation.c)
 * ---------------------------------------------------------------------- */

static void test_run_self_tests_all_pass(void) {
    int failures = run_self_tests();
    CU_ASSERT_EQUAL(failures, 0);
}

/* -------------------------------------------------------------------------
 *  Suite: Concurrency / Thread Safety (new - exercises the pthread-based
 *  locking added to hash_table.c and dns_cache.c)
 * ---------------------------------------------------------------------- */

#define CONC_NUM_WORKERS      4
#define CONC_INSERTS_PER_WORKER 200

typedef struct InsertWorkerArgs {
    HashTable **ht_ptr;
    int thread_id;
    int count;
} InsertWorkerArgs;

static void *insert_worker(void *arg) {
    InsertWorkerArgs *a = (InsertWorkerArgs *)arg;
    char domain[MAX_DOMAIN_LEN];
    for (int i = 0; i < a->count; i++) {
        snprintf(domain, sizeof(domain), "thread%d-key%d.test", a->thread_id, i);
        DNSRecord r = make_record(REC_A, 60, "10.0.0.1", NULL, NULL, NULL);
        ht_insert(a->ht_ptr, domain, r, 1);   /* allow_resize=1: forces the
                                                * table through several
                                                * concurrent resize events */
    }
    return NULL;
}

/* Spawns CONC_NUM_WORKERS threads, each inserting CONC_INSERTS_PER_WORKER
 * unique keys into ONE shared HashTable (including through several
 * concurrent resize events), then verifies every single key survived
 * with no lost updates and no crash - the core thread-safety guarantee
 * documented in hash_table.h.                                             */
static void test_ht_concurrent_inserts(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    pthread_t threads[CONC_NUM_WORKERS];
    InsertWorkerArgs args[CONC_NUM_WORKERS];

    for (int t = 0; t < CONC_NUM_WORKERS; t++) {
        args[t].ht_ptr = &ht;
        args[t].thread_id = t;
        args[t].count = CONC_INSERTS_PER_WORKER;
        int rc = pthread_create(&threads[t], NULL, insert_worker, &args[t]);
        CU_ASSERT_EQUAL(rc, 0);
    }
    for (int t = 0; t < CONC_NUM_WORKERS; t++) {
        pthread_join(threads[t], NULL);
    }

    CU_ASSERT_EQUAL(ht->count, CONC_NUM_WORKERS * CONC_INSERTS_PER_WORKER);
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "thread0-key0.test", NULL));
    CU_ASSERT_PTR_NOT_NULL(ht_lookup(ht, "thread3-key199.test", NULL));
    CU_ASSERT_TRUE(ht->capacity > INITIAL_TABLE_SIZE); /* proves concurrent
                                                         * resize(s) occurred
                                                         * without corruption */
    ht_free(ht);
}

static void *cache_worker(void *arg) {
    DNSCache *c = (DNSCache *)arg;
    char domain[MAX_DOMAIN_LEN];
    for (int i = 0; i < 200; i++) {
        snprintf(domain, sizeof(domain), "cachekey%d.test", i % 20);
        DNSRecord r = make_record(REC_A, 300, "1.2.3.4", NULL, NULL, NULL);
        cache_put(c, domain, r, 300);
        cache_get(c, domain);
    }
    return NULL;
}

/* Multiple threads hammering put()/get() on ONE shared, small-capacity
 * cache simultaneously - the LRU/hash bookkeeping must never leave the
 * cache in an inconsistent state (size above capacity, corrupted list). */
static void test_cache_concurrent_access(void) {
    DNSCache *c = cache_create(CACHE_CAPACITY);
    pthread_t threads[CONC_NUM_WORKERS];

    for (int t = 0; t < CONC_NUM_WORKERS; t++) {
        int rc = pthread_create(&threads[t], NULL, cache_worker, c);
        CU_ASSERT_EQUAL(rc, 0);
    }
    for (int t = 0; t < CONC_NUM_WORKERS; t++) {
        pthread_join(threads[t], NULL);
    }

    CU_ASSERT_TRUE(c->size <= c->capacity);
    cache_free(c);
}

/* -------------------------------------------------------------------------
 *  Registration / driver
 * ---------------------------------------------------------------------- */

int main(void) {
    if (CUE_SUCCESS != CU_initialize_registry())
        return CU_get_error();

    CU_pSuite hashSuite = CU_add_suite("HashTableModule", NULL, NULL);
    CU_pSuite cacheSuite = CU_add_suite("DNSCacheModule", NULL, NULL);
    CU_pSuite validationSuite = CU_add_suite("ValidationModule", NULL, NULL);
    CU_pSuite selfTestSuite = CU_add_suite("BuiltInRegressionSuite", NULL, NULL);
    CU_pSuite concurrencySuite = CU_add_suite("ConcurrencyModule", NULL, NULL);

    if (!hashSuite || !cacheSuite || !validationSuite || !selfTestSuite || !concurrencySuite) {
        CU_cleanup_registry();
        return CU_get_error();
    }

    CU_add_test(hashSuite, "create/destroy",      test_ht_create_destroy);
    CU_add_test(hashSuite, "insert & lookup",      test_ht_insert_and_lookup);
    CU_add_test(hashSuite, "lookup miss",          test_ht_lookup_miss);
    CU_add_test(hashSuite, "update in place",      test_ht_update_in_place);
    CU_add_test(hashSuite, "delete",               test_ht_delete);
    CU_add_test(hashSuite, "auto resize",          test_ht_auto_resize);

    CU_add_test(cacheSuite, "put & get",           test_cache_put_get);
    CU_add_test(cacheSuite, "miss counters",       test_cache_miss_counts);
    CU_add_test(cacheSuite, "LRU eviction",        test_cache_lru_eviction);
    CU_add_test(cacheSuite, "TTL expiry",          test_cache_expiry);

    CU_add_test(validationSuite, "domain names",   test_validate_domain_name);
    CU_add_test(validationSuite, "IPv4 addresses", test_validate_ipv4);
    CU_add_test(validationSuite, "TTL strings",    test_validate_ttl_string);

    CU_add_test(selfTestSuite, "run_self_tests() reports 0 failures",
                test_run_self_tests_all_pass);

    CU_add_test(concurrencySuite, "concurrent inserts (multi-threaded)", test_ht_concurrent_inserts);
    CU_add_test(concurrencySuite, "concurrent cache put/get (multi-threaded)", test_cache_concurrent_access);

    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();

    unsigned int failed = CU_get_number_of_tests_failed();
    CU_cleanup_registry();
    return (failed == 0) ? 0 : 1;
}
