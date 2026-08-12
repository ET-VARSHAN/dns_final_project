/* ============================================================================
 *  MODULE 8: TESTING & VALIDATION MODULE
 *  File: validation.c
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include "../include/validation.h"
#include "../include/collision_handling.h"
#include "../include/logger.h"

/* ------------------------------ INPUT VALIDATION --------------------------- */

int validate_domain_name(const char *domain) {
    size_t len = strlen(domain);
    if (len == 0 || len >= MAX_DOMAIN_LEN) return 0;
    if (domain[0] == '.' || domain[0] == '-') return 0;
    if (domain[len - 1] == '.' || domain[len - 1] == '-') return 0;

    int has_dot = 0;
    for (size_t i = 0; i < len; i++) {
        char c = domain[i];
        if (isalnum((unsigned char)c) || c == '-' || c == '.') {
            if (c == '.') has_dot = 1;
            continue;
        }
        return 0;
    }
    return has_dot; /* require at least one '.' e.g. "example.com" */
}

int validate_ipv4(const char *ip) {
    int segments = 0;
    int value = -1;
    int digits = 0;

    for (const char *p = ip; ; p++) {
        if (*p == '.' || *p == '\0') {
            if (digits == 0 || digits > 3) return 0;
            if (value < 0 || value > 255) return 0;
            segments++;
            value = -1;
            digits = 0;
            if (*p == '\0') break;
        } else if (isdigit((unsigned char)*p)) {
            if (value < 0) value = 0;
            value = value * 10 + (*p - '0');
            digits++;
        } else {
            return 0; /* not IPv4 - fine, caller treats as opaque value */
        }
    }
    return segments == 4;
}

int validate_ttl_string(const char *ttl_str, unsigned int *out_ttl) {
    if (!ttl_str || strlen(ttl_str) == 0) return 0;
    for (const char *p = ttl_str; *p; p++) {
        if (!isdigit((unsigned char)*p)) return 0;
    }
    long v = atol(ttl_str);
    if (v < 1 || v > 604800) return 0;
    if (out_ttl) *out_ttl = (unsigned int)v;
    return 1;
}

/* -------------------------------- TEST SUITE -------------------------------- */

static int g_tests_run = 0;
static int g_tests_failed = 0;

static void check(const char *name, int condition) {
    g_tests_run++;
    if (condition) {
        printf("  [PASS] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        g_tests_failed++;
        log_message(LOG_ERROR, "Self-test failed: %s", name);
    }
}

static void test_hash_table_basic(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord r = make_record(REC_A, 60, "1.2.3.4", NULL, NULL, NULL);

    ht_insert(&ht, "example.com", r, 1);
    check("hash_table: insert increases count", ht->count == 1);

    DNSRecord *found = ht_lookup(ht, "example.com", NULL);
    check("hash_table: lookup finds inserted record", found != NULL);
    check("hash_table: lookup returns correct IP",
          found && strcmp(found->ips[0], "1.2.3.4") == 0);

    DNSRecord *missing = ht_lookup(ht, "nowhere.tld", NULL);
    check("hash_table: lookup of missing key returns NULL", missing == NULL);

    int deleted = ht_delete(ht, "example.com");
    check("hash_table: delete removes existing key", deleted == 1);
    check("hash_table: count decreases after delete", ht->count == 0);

    ht_free(ht);
}

static void test_hash_table_update(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord r1 = make_record(REC_A, 60, "1.1.1.1", NULL, NULL, NULL);
    DNSRecord r2 = make_record(REC_A, 60, "2.2.2.2", NULL, NULL, NULL);

    ht_insert(&ht, "dup.com", r1, 1);
    ht_insert(&ht, "dup.com", r2, 1);
    check("hash_table: re-inserting same key does not duplicate", ht->count == 1);

    DNSRecord *found = ht_lookup(ht, "dup.com", NULL);
    check("hash_table: re-insert updates value in place",
          found && strcmp(found->ips[0], "2.2.2.2") == 0);

    ht_free(ht);
}

static void test_hash_table_resize(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    char domain[32];
    for (int i = 0; i < 100; i++) {
        snprintf(domain, sizeof(domain), "resize%d.test", i);
        DNSRecord r = make_record(REC_A, 60, "10.0.0.1", NULL, NULL, NULL);
        ht_insert(&ht, domain, r, 1);
    }
    check("hash_table: capacity grows past initial size after many inserts",
          ht->capacity > INITIAL_TABLE_SIZE);
    check("hash_table: all 100 records present after resize", ht->count == 100);

    int all_found = 1;
    for (int i = 0; i < 100; i++) {
        snprintf(domain, sizeof(domain), "resize%d.test", i);
        if (!ht_lookup(ht, domain, NULL)) { all_found = 0; break; }
    }
    check("hash_table: every record still retrievable after resize", all_found);
    check("collision_handling: chaining remains healthy after resize",
          collision_health_check(ht));

    ht_free(ht);
}

static void test_case_insensitivity(void) {
    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSRecord r = make_record(REC_A, 60, "9.9.9.9", NULL, NULL, NULL);
    ht_insert(&ht, "MixedCase.COM", r, 1);
    DNSRecord *found = ht_lookup(ht, "mixedcase.com", NULL);
    check("hash_table: lookups are case-insensitive", found != NULL);
    ht_free(ht);
}

static void test_cache_hit_miss(void) {
    DNSCache *cache = cache_create(4);
    DNSRecord r = make_record(REC_A, 5, "5.5.5.5", NULL, NULL, NULL);

    check("cache: miss on empty cache", cache_get(cache, "notyet.com") == NULL);
    cache_put(cache, "notyet.com", r, 5);
    DNSRecord *found = cache_get(cache, "notyet.com");
    check("cache: hit after put", found != NULL);
    check("cache: hit counter incremented", cache->hits == 1);
    check("cache: miss counter incremented once", cache->misses == 1);

    cache_free(cache);
}

static void test_cache_lru_eviction(void) {
    DNSCache *cache = cache_create(2); /* tiny capacity forces eviction */
    DNSRecord r = make_record(REC_A, 60, "1.1.1.1", NULL, NULL, NULL);

    cache_put(cache, "a.com", r, 60);
    cache_put(cache, "b.com", r, 60);
    cache_get(cache, "a.com");           /* touch a.com -> b.com becomes LRU */
    cache_put(cache, "c.com", r, 60);    /* should evict b.com, not a.com    */

    check("cache: LRU eviction keeps recently used entry",
          cache_get(cache, "a.com") != NULL);
    check("cache: LRU eviction removed least-recently-used entry",
          cache->evictions >= 1);

    cache_free(cache);
}

static void test_cache_ttl_expiry(void) {
    DNSCache *cache = cache_create(4);
    DNSRecord r = make_record(REC_A, 1, "1.1.1.1", NULL, NULL, NULL);
    cache_put(cache, "expiring.com", r, 1); /* 1 second TTL */
    sleep(2);
    DNSRecord *found = cache_get(cache, "expiring.com");
    check("cache: entry expires after its TTL elapses", found == NULL);
    check("cache: expiration counter incremented", cache->expirations >= 1);
    cache_free(cache);
}

static void test_input_validation(void) {
    check("validation: accepts well-formed domain", validate_domain_name("example.com"));
    check("validation: rejects empty domain", !validate_domain_name(""));
    check("validation: rejects domain starting with dot", !validate_domain_name(".bad.com"));
    check("validation: rejects domain with no dot", !validate_domain_name("localhost"));
    check("validation: accepts valid IPv4", validate_ipv4("192.168.1.1"));
    check("validation: rejects out-of-range IPv4 octet", !validate_ipv4("300.1.1.1"));
    check("validation: rejects malformed IPv4", !validate_ipv4("1.2.3"));

    unsigned int ttl = 0;
    check("validation: accepts valid TTL", validate_ttl_string("300", &ttl) && ttl == 300);
    check("validation: rejects zero TTL", !validate_ttl_string("0", &ttl));
    check("validation: rejects non-numeric TTL", !validate_ttl_string("abc", &ttl));
}

int run_self_tests(void) {
    g_tests_run = 0;
    g_tests_failed = 0;

    printf("\n===================== RUNNING AUTOMATED SELF-TESTS =====================\n");

    printf(" -- Hash Table Module --\n");
    test_hash_table_basic();
    test_hash_table_update();
    test_case_insensitivity();

    printf(" -- Hash Table + Collision Handling Modules (stress) --\n");
    test_hash_table_resize();

    printf(" -- DNS Cache Module --\n");
    test_cache_hit_miss();
    test_cache_lru_eviction();
    test_cache_ttl_expiry();

    printf(" -- Validation helpers --\n");
    test_input_validation();

    printf("--------------------------------------------------------------------------\n");
    printf(" RESULT: %d/%d tests passed", g_tests_run - g_tests_failed, g_tests_run);
    if (g_tests_failed == 0) printf("  -> ALL TESTS PASSED\n");
    else printf("  -> %d TEST(S) FAILED\n", g_tests_failed);
    printf("==========================================================================\n");

    return g_tests_failed;
}
