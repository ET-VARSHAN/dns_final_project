/* ============================================================================
 *  MODULE 4: COLLISION HANDLING MODULE
 *  File: collision_handling.c
 * ==========================================================================*/

#include <stdio.h>
#include "../include/collision_handling.h"

void collision_print_stats(HashTable *ht) {
    int longest_chain = 0;
    int empty_buckets = 0;
    int used_buckets = 0;
    long total_chain_len = 0;

    for (int i = 0; i < ht->capacity; i++) {
        int chain_len = 0;
        HashNode *node = ht->buckets[i];
        while (node) { chain_len++; node = node->next; }
        if (chain_len == 0) empty_buckets++;
        else used_buckets++;
        if (chain_len > longest_chain) longest_chain = chain_len;
        total_chain_len += chain_len;
    }

    double load_factor = (double)ht->count / (double)ht->capacity;
    double avg_chain = used_buckets ? (double)total_chain_len / used_buckets : 0.0;
    double avg_probes = ht->total_lookups ?
        (double)ht->lookup_probes / (double)ht->total_lookups : 0.0;

    printf("\n----------------------- HASH TABLE STATISTICS -----------------------\n");
    printf("  Bucket capacity              : %d\n", ht->capacity);
    printf("  Records stored                : %d\n", ht->count);
    printf("  Load factor                   : %.3f\n", load_factor);
    printf("  Empty buckets                  : %d (%.1f%%)\n",
           empty_buckets, 100.0 * empty_buckets / ht->capacity);
    printf("  Used buckets                   : %d\n", used_buckets);
    printf("  Longest chain (worst case)     : %d\n", longest_chain);
    printf("  Average chain length (used)    : %.3f\n", avg_chain);
    printf("  Total insertions (lifetime)    : %ld\n", ht->total_insertions);
    printf("  Total collisions (lifetime)    : %ld\n", ht->total_collisions);
    printf("  Total lookups (lifetime)       : %ld\n", ht->total_lookups);
    printf("  Average probes per lookup      : %.3f  (1.0 == perfect O(1))\n", avg_probes);

    /* Educational diagnostic: djb2 vs FNV-1a spread on one sample key */
    for (int i = 0; i < ht->capacity; i++) {
        if (ht->buckets[i]) {
            unsigned long h1 = djb2_hash(ht->buckets[i]->key);
            unsigned long h2 = fnv1a_hash(ht->buckets[i]->key);
            printf("  Sample key '%s': djb2=%lu  fnv1a=%lu\n",
                   ht->buckets[i]->key, h1, h2);
            break;
        }
    }
    printf("-----------------------------------------------------------------------\n");
}

void collision_print_distribution(HashTable *ht, int max_buckets_to_show) {
    int shown = ht->capacity < max_buckets_to_show ? ht->capacity : max_buckets_to_show;
    printf("\n---------------- BUCKET DISTRIBUTION (first %d buckets) ----------------\n", shown);
    for (int i = 0; i < shown; i++) {
        int chain_len = 0;
        HashNode *node = ht->buckets[i];
        while (node) { chain_len++; node = node->next; }
        printf("  [%3d] ", i);
        for (int j = 0; j < chain_len && j < 40; j++) putchar('#');
        printf("  (%d)\n", chain_len);
    }
    printf("-----------------------------------------------------------------------\n");
}

int collision_health_check(HashTable *ht) {
    if (ht->count == 0) return 1;
    int longest_chain = 0;
    for (int i = 0; i < ht->capacity; i++) {
        int chain_len = 0;
        HashNode *node = ht->buckets[i];
        while (node) { chain_len++; node = node->next; }
        if (chain_len > longest_chain) longest_chain = chain_len;
    }
    double load_factor = (double)ht->count / (double)ht->capacity;
    /* Healthy chaining: nothing wildly out of proportion to the load factor */
    return (longest_chain <= (int)(load_factor * 10) + 6);
}
