/* ============================================================================
 *  MODULE 10: DEPLOYMENT & PROJECT CLOSURE MODULE
 *  File: resolver.c
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../include/resolver.h"
#include "../include/file_storage.h"
#include "../include/logger.h"

/* Simulated upstream infrastructure - mirrors real-world DNS: root
 * servers, TLD servers, and public resolvers like BIND / Google DNS /
 * Cloudflare DNS. Loaded from data/upstream_servers.txt (see
 * load_upstream_servers()) so no IP data is hardcoded in this file; a
 * minimal built-in fallback is used only if that file cannot be read. */
typedef struct UpstreamServer {
    char name[80];
    char ip[MAX_IP_LEN];
    int  simulated_latency_ms;
} UpstreamServer;

static UpstreamServer g_upstream_servers[MAX_UPSTREAM_SERVERS];
static int g_num_upstream_servers = 0;

/* Reads UPSTREAM_DATA_FILE (name,ip,latency_ms per line) into
 * g_upstream_servers. Falls back to a tiny built-in default set (and logs
 * a warning) if the data file is missing, so the program still runs. */
static void load_upstream_servers(void) {
    g_num_upstream_servers = 0;
    FILE *fp = fopen(UPSTREAM_DATA_FILE, "r");
    if (fp) {
        char line[160];
        while (fgets(line, sizeof(line), fp) &&
               g_num_upstream_servers < MAX_UPSTREAM_SERVERS) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
                line[--len] = '\0';
            }
            if (len == 0 || line[0] == '#') continue;

            char *name = strtok(line, ",");
            char *ip   = strtok(NULL, ",");
            char *lat  = strtok(NULL, ",");
            if (!name || !ip || !lat) continue;

            UpstreamServer *s = &g_upstream_servers[g_num_upstream_servers];
            strncpy(s->name, name, sizeof(s->name) - 1);
            s->name[sizeof(s->name) - 1] = '\0';
            strncpy(s->ip, ip, sizeof(s->ip) - 1);
            s->ip[sizeof(s->ip) - 1] = '\0';
            s->simulated_latency_ms = atoi(lat);
            g_num_upstream_servers++;
        }
        fclose(fp);
        log_message(LOG_INFO, "Loaded %d upstream server entries from '%s'",
                    g_num_upstream_servers, UPSTREAM_DATA_FILE);
    }

    if (g_num_upstream_servers == 0) {
        log_message(LOG_WARN, "'%s' missing/empty - upstream walk narration "
                    "will be skipped until it is restored", UPSTREAM_DATA_FILE);
    }
}

static void simulate_recursive_walk(void) {
    if (g_num_upstream_servers == 0) load_upstream_servers();
    if (g_num_upstream_servers == 0) {
        printf("\n   (cache miss - upstream server list unavailable, "
               "see %s)\n", UPSTREAM_DATA_FILE);
        return;
    }
    printf("\n   Performing recursive resolution walk (cache miss)...\n");
    for (int i = 0; i < g_num_upstream_servers; i++) {
        printf("     -> Querying %-38s (%s) ... %dms\n",
               g_upstream_servers[i].name,
               g_upstream_servers[i].ip,
               g_upstream_servers[i].simulated_latency_ms);
    }
}

void resolve_domain(HashTable **ht, DNSCache *cache, const char *domain_in, int verbose) {
    HashTable *table = *ht;
    char domain[MAX_DOMAIN_LEN];
    strncpy(domain, domain_in, MAX_DOMAIN_LEN - 1);
    domain[MAX_DOMAIN_LEN - 1] = '\0';
    to_lowercase(domain);

    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    DNSRecord *cached = cache_get(cache, domain);
    if (cached) {
        clock_gettime(CLOCK_MONOTONIC, &t_end);
        printf("\n[CACHE HIT] %s\n", domain);
        printf("   Type: %-6s  Resolved IP: %-16s  TTL: %us\n",
               record_type_name(cached->type), record_next_ip(cached), cached->ttl);
        if (verbose)
            printf("   Lookup time: %.4f ms (served from resolver cache)\n",
                   elapsed_ms_between(t_start, t_end));
        log_message(LOG_INFO, "Resolved '%s' via CACHE HIT", domain);
        return;
    }

    int probes = 0;
    DNSRecord *record = ht_lookup(table, domain, &probes);
    if (!record) {
        if (verbose) simulate_recursive_walk();
        clock_gettime(CLOCK_MONOTONIC, &t_end);
        printf("\n[NXDOMAIN] '%s' could not be resolved (not found in any zone).\n", domain);
        if (verbose)
            printf("   Total resolution time: %.4f ms\n", elapsed_ms_between(t_start, t_end));
        log_message(LOG_WARN, "NXDOMAIN for '%s'", domain);
        return;
    }

    /* Follow a single-level CNAME chain if present (simplified) */
    DNSRecord resolved = *record;
    if (resolved.type == REC_CNAME && resolved.ip_count > 0) {
        DNSRecord *target = ht_lookup(table, resolved.ips[0], NULL);
        if (target) {
            printf("\n[CNAME] %s -> %s\n", domain, resolved.ips[0]);
            resolved = *target;
        }
    }

    cache_put(cache, domain, resolved, resolved.ttl > 0 ? resolved.ttl : DEFAULT_TTL_SECONDS);

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    printf("\n[CACHE MISS -> RESOLVED] %s\n", domain);
    printf("   Type: %-6s  Resolved IP: %-16s  TTL: %us  (hash probes: %d)\n",
           record_type_name(resolved.type), record_next_ip(&resolved), resolved.ttl, probes);
    if (verbose)
        printf("   Total resolution time: %.4f ms (authoritative table + cache insert)\n",
               elapsed_ms_between(t_start, t_end));
    log_message(LOG_INFO, "Resolved '%s' via authoritative table (probes=%d)", domain, probes);
}

/* Loads the authoritative zone table from the external data file
 * (SEED_DATA_FILE, see include/dns_types.h) rather than from hardcoded
 * values in this source file - see data/ip_records.txt. No IP/domain
 * data is embedded in this source file, including on failure: if the
 * data file is missing or empty, the table is simply left empty (the
 * user can still add records via the menu or load a different file). */
void seed_records(HashTable **ht) {
    int loaded = file_storage_load(ht, SEED_DATA_FILE);

    if (loaded <= 0) {
        log_message(LOG_WARN, "'%s' missing/empty - starting with an empty "
                    "zone table (add records via the menu, or restore the "
                    "data file)", SEED_DATA_FILE);
    }

    load_upstream_servers();

    printf("[SEED] %d real-world style records loaded into the authoritative "
           "zone table (source: %s).\n", (*ht)->count, SEED_DATA_FILE);
    log_message(LOG_INFO, "Seeded demo records, table now has %d entries", (*ht)->count);
}

void bulk_generate_records(HashTable **ht, int count) {
    char domain[MAX_DOMAIN_LEN];
    for (int i = 0; i < count; i++) {
        snprintf(domain, sizeof(domain), "host%d.loadtest.net", i);
        char ip[MAX_IP_LEN];
        snprintf(ip, sizeof(ip), "10.%d.%d.%d", (i / 65536) % 256, (i / 256) % 256, i % 256);
        DNSRecord r = make_record(REC_A, DEFAULT_TTL_SECONDS, ip, NULL, NULL, NULL);
        ht_insert(ht, domain, r, 1);
    }
    printf("[BULK] Generated and inserted %d synthetic records "
           "(simulating large-scale network environment).\n", count);
    log_message(LOG_INFO, "Bulk-generated %d synthetic records", count);
}

void batch_resolve_demo(HashTable **ht, DNSCache *cache) {
    const char *demo_domains[] = {
        "google.com", "www.google.com", "github.com", "cloudflare.com",
        "anthropic.com", "cdn.example.com", "cdn.example.com",
        "cdn.example.com", "intranet.company.local", "no-such-domain.tld",
        "google.com" /* second time => should be a cache hit */
    };
    int n = (int)(sizeof(demo_domains) / sizeof(demo_domains[0]));
    printf("\n[DEMO] Resolving %d real-world-style domains in sequence...\n", n);
    for (int i = 0; i < n; i++) {
        resolve_domain(ht, cache, demo_domains[i], 0);
    }
    printf("\n[DEMO] Notice google.com's second lookup was a CACHE HIT, and\n");
    printf("       cdn.example.com rotated through different IPs - this is\n");
    printf("       exactly how CDN load balancing and resolver caching work\n");
    printf("       in real infrastructure (Cloudflare / Google DNS / BIND).\n");
}

void run_benchmark(HashTable *ht, int n) {
    if (ht->count == 0) {
        printf("Table is empty - load or seed some records before benchmarking.\n");
        return;
    }

    char **keys = (char **)malloc(sizeof(char *) * (size_t)ht->count);
    if (!keys) {
        fprintf(stderr, "FATAL: out of memory while allocating benchmark key array\n");
        log_message(LOG_ERROR, "run_benchmark: malloc failed for %d keys", ht->count);
        exit(1);
    }
    int k = 0;
    for (int i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            keys[k++] = node->key;
            node = node->next;
        }
    }

    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    volatile long dummy = 0;
    for (int i = 0; i < n; i++) {
        int idx = rand() % k;
        DNSRecord *r = ht_lookup(ht, keys[idx], NULL);
        if (r) dummy += r->ip_count;
    }

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    double total_ms = elapsed_ms_between(t_start, t_end);

    printf("\n----------------------- BENCHMARK RESULTS -----------------------\n");
    printf("  Records in table         : %d\n", ht->count);
    printf("  Buckets (capacity)       : %d\n", ht->capacity);
    printf("  Total lookups performed  : %d\n", n);
    printf("  Total time               : %.3f ms\n", total_ms);
    printf("  Average time / lookup    : %.6f ms\n", total_ms / n);
    printf("  Lookups per second       : %.0f\n", (n / (total_ms / 1000.0)));
    printf("  (checksum %ld, ignore)\n", dummy);
    printf("-------------------------------------------------------------------\n");

    log_message(LOG_INFO, "Benchmark: %d lookups in %.3fms (%.0f lookups/sec)",
                n, total_ms, n / (total_ms / 1000.0));
    free(keys);
}
