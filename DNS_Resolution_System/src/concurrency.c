/* ============================================================================
 *  MODULE 11: CONCURRENCY MODULE
 *  File: concurrency.c
 *
 *  Multi-threaded, read-only benchmark built on top of Module 3 (Hash
 *  Table) and Module 5 (DNS Cache). Every worker thread calls the same
 *  public ht_lookup() / cache_get() / cache_put() functions any other
 *  caller would use - the thread-safety comes entirely from the mutexes
 *  those two modules already own internally, not from anything in this
 *  file. This module is only responsible for: taking a stable snapshot of
 *  the keys to query, spawning/joining the worker threads, and reporting
 *  aggregate + per-thread timing.
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include "../include/concurrency.h"
#include "../include/dns_types.h"
#include "../include/logger.h"

/* --------------------------- WORKER ARGUMENTS ------------------------------ */

typedef struct BenchWorkerArgs {
    HashTable   *ht;
    DNSCache    *cache;
    char       **keys;
    int          key_count;
    int          lookups;
    unsigned int seed;
    long         hits;          /* results, filled in by the worker         */
    double       elapsed_ms;
} BenchWorkerArgs;

/* --------------------------- WORKER FUNCTION ------------------------------- */

static void *bench_worker(void *arg) {
    BenchWorkerArgs *a = (BenchWorkerArgs *)arg;
    unsigned int rng_state = a->seed;
    long local_hits = 0;

    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    for (int i = 0; i < a->lookups; i++) {
        /* rand_r() is the thread-safe, re-entrant form of rand() - each
         * worker keeps its own rng_state so threads never share/race on
         * libc's global rand() state.                                    */
        int idx = rand_r(&rng_state) % a->key_count;
        const char *domain = a->keys[idx];

        DNSRecord *rec = cache_get(a->cache, domain);
        if (!rec) {
            rec = ht_lookup(a->ht, domain, NULL);
            if (rec) {
                cache_put(a->cache, domain, *rec, rec->ttl);
            }
        }
        if (rec) local_hits++;
    }

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    a->hits = local_hits;
    a->elapsed_ms = elapsed_ms_between(t_start, t_end);
    return NULL;
}

/* ----------------------------- PUBLIC ENTRY -------------------------------- */

void run_concurrent_benchmark(HashTable *ht, DNSCache *cache, int num_threads, int lookups_per_thread) {
    if (ht->count == 0) {
        printf("Table is empty - load or seed some records before benchmarking.\n");
        return;
    }
    if (num_threads < 1) num_threads = DEFAULT_THREAD_COUNT;
    if (num_threads > MAX_THREAD_COUNT) num_threads = MAX_THREAD_COUNT;
    if (lookups_per_thread <= 0) lookups_per_thread = BENCHMARK_DEFAULT_N / num_threads;

    /* Snapshot the current keys once, single-threaded, before spawning
     * workers - the workers themselves only ever read this array.        */
    char **keys = (char **)malloc(sizeof(char *) * (size_t)ht->count);
    if (!keys) {
        fprintf(stderr, "FATAL: out of memory while allocating benchmark key array\n");
        log_message(LOG_ERROR, "run_concurrent_benchmark: malloc failed for %d keys", ht->count);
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

    pthread_t *threads = (pthread_t *)malloc(sizeof(pthread_t) * (size_t)num_threads);
    BenchWorkerArgs *args = (BenchWorkerArgs *)malloc(sizeof(BenchWorkerArgs) * (size_t)num_threads);
    if (!threads || !args) {
        fprintf(stderr, "FATAL: out of memory allocating thread bookkeeping\n");
        log_message(LOG_ERROR, "run_concurrent_benchmark: malloc failed for thread arrays");
        free(keys); free(threads); free(args);
        exit(1);
    }

    struct timespec wall_start, wall_end;
    clock_gettime(CLOCK_MONOTONIC, &wall_start);

    for (int t = 0; t < num_threads; t++) {
        args[t].ht = ht;
        args[t].cache = cache;
        args[t].keys = keys;
        args[t].key_count = k;
        args[t].lookups = lookups_per_thread;
        args[t].seed = (unsigned int)time(NULL) ^ ((unsigned int)t * 2654435761u + 1u);
        args[t].hits = 0;
        args[t].elapsed_ms = 0.0;
        int rc = pthread_create(&threads[t], NULL, bench_worker, &args[t]);
        if (rc != 0) {
            fprintf(stderr, "FATAL: worker thread startup failed for worker %d (rc=%d)\n", t, rc);
            log_message(LOG_ERROR, "run_concurrent_benchmark: worker thread startup failed (rc=%d)", rc);
            exit(1);
        }
    }

    long total_hits = 0;
    for (int t = 0; t < num_threads; t++) {
        pthread_join(threads[t], NULL);
        total_hits += args[t].hits;
    }

    clock_gettime(CLOCK_MONOTONIC, &wall_end);
    double wall_ms = elapsed_ms_between(wall_start, wall_end);
    int total_lookups = num_threads * lookups_per_thread;

    printf("\n----------------- CONCURRENT BENCHMARK RESULTS -------------------\n");
    printf("  Records in table         : %d\n", ht->count);
    printf("  Worker threads           : %d\n", num_threads);
    printf("  Lookups per thread       : %d\n", lookups_per_thread);
    printf("  Total lookups performed  : %d\n", total_lookups);
    printf("  Total hits (cache+table) : %ld\n", total_hits);
    printf("  Wall-clock time          : %.3f ms\n", wall_ms);
    printf("  Aggregate lookups/sec    : %.0f\n", total_lookups / (wall_ms / 1000.0));
    for (int t = 0; t < num_threads; t++) {
        printf("    Thread %2d: %d lookups in %.3f ms (%.0f/sec)\n",
               t, lookups_per_thread, args[t].elapsed_ms,
               lookups_per_thread / (args[t].elapsed_ms / 1000.0));
    }
    printf("---------------------------------------------------------------------\n");

    log_message(LOG_INFO, "Concurrent benchmark: %d threads x %d lookups = %d total in "
                "%.3fms (%.0f lookups/sec aggregate)",
                num_threads, lookups_per_thread, total_lookups,
                wall_ms, total_lookups / (wall_ms / 1000.0));

    free(threads);
    free(args);
    free(keys);
}
