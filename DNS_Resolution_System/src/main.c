/* ============================================================================
 *  MODULE 10: DEPLOYMENT & PROJECT CLOSURE MODULE
 *  File: main.c
 *
 *  PROJECT TITLE:
 *      DNS Resolution System using Hash Table-Based Fast Lookup
 *
 *  This is the final integration point: it wires together every module
 *  (1-9) into one running program, initializes logging, seeds the
 *  authoritative zone table, and drives the interactive menu loop until
 *  the user exits, at which point everything is cleanly shut down and
 *  freed - i.e. "project closure" for a single run of the system.
 *
 *  COMPILE:  make            (see Makefile - builds every module)
 *  RUN:      ./dns_system
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../include/dns_types.h"
#include "../include/hash_table.h"
#include "../include/collision_handling.h"
#include "../include/dns_cache.h"
#include "../include/file_storage.h"
#include "../include/logger.h"
#include "../include/validation.h"
#include "../include/ui.h"
#include "../include/resolver.h"
#include "../include/concurrency.h"

int main(void) {
    srand((unsigned int)time(NULL));
    log_init(LOG_FILE_DEFAULT, LOG_INFO);

    ui_print_banner();

    HashTable *ht = ht_create(INITIAL_TABLE_SIZE);
    DNSCache  *cache = cache_create(CACHE_CAPACITY);

    seed_records(&ht);

    int choice = -1;
    char input[32];

    while (choice != 0) {
        ui_print_menu();
        safe_read_line(input, sizeof(input));
        choice = atoi(input);

        switch (choice) {
            case 1:
                ui_resolve_interactive(&ht, cache);
                break;
            case 2:
                ui_add_record_interactive(&ht);
                break;
            case 3:
                ui_delete_record_interactive(ht);
                break;
            case 4:
                ui_print_all_records(ht);
                break;
            case 5:
                collision_print_stats(ht);
                break;
            case 6:
                collision_print_distribution(ht, 32);
                break;
            case 7:
                cache_print(cache);
                break;
            case 8:
                cache_purge_expired(cache);
                printf("Expired cache entries purged.\n");
                break;
            case 9: {
                char n_str[16];
                printf("How many synthetic records to generate? ");
                safe_read_line(n_str, sizeof(n_str));
                int n = atoi(n_str);
                if (n <= 0) n = 1000;
                bulk_generate_records(&ht, n);
                break;
            }
            case 10: {
                char n_str[16];
                printf("How many random lookups for the benchmark? (default %d): ",
                       BENCHMARK_DEFAULT_N);
                safe_read_line(n_str, sizeof(n_str));
                int n = atoi(n_str);
                if (n <= 0) n = BENCHMARK_DEFAULT_N;
                run_benchmark(ht, n);
                break;
            }
            case 11:
                seed_records(&ht);
                break;
            case 12:
                batch_resolve_demo(&ht, cache);
                break;
            case 13: {
                char fname[128];
                printf("Filename to save to (default %s): ", ZONE_FILE_DEFAULT);
                safe_read_line(fname, sizeof(fname));
                const char *target = strlen(fname) > 0 ? fname : ZONE_FILE_DEFAULT;
                int n = file_storage_save(ht, target);
                if (n >= 0) printf("Saved %d records to '%s'.\n", n, target);
                else printf("Failed to save zone file.\n");
                break;
            }
            case 14: {
                char fname[128];
                printf("Filename to load from (default %s): ", ZONE_FILE_DEFAULT);
                safe_read_line(fname, sizeof(fname));
                const char *target = strlen(fname) > 0 ? fname : ZONE_FILE_DEFAULT;
                int n = file_storage_load(&ht, target);
                if (n >= 0) printf("Loaded %d records from '%s'.\n", n, target);
                else printf("Failed to load zone file (does it exist?).\n");
                break;
            }
            case 15:
                run_self_tests();
                break;
            case 16: {
                char t_str[16], n_str[16];
                printf("How many worker threads? (default %d): ", DEFAULT_THREAD_COUNT);
                safe_read_line(t_str, sizeof(t_str));
                int threads = atoi(t_str);
                if (threads <= 0) threads = DEFAULT_THREAD_COUNT;
                printf("How many lookups per thread? (default %d): ",
                       BENCHMARK_DEFAULT_N / DEFAULT_THREAD_COUNT);
                safe_read_line(n_str, sizeof(n_str));
                int per_thread = atoi(n_str);
                if (per_thread <= 0) per_thread = BENCHMARK_DEFAULT_N / DEFAULT_THREAD_COUNT;
                run_concurrent_benchmark(ht, cache, threads, per_thread);
                break;
            }
            case 0:
                printf("Shutting down DNS resolution system. Goodbye!\n");
                break;
            default:
                printf("Invalid option. Please choose a number from the menu.\n");
        }
    }

    ht_free(ht);
    cache_free(cache);
    log_close();
    return 0;
}
