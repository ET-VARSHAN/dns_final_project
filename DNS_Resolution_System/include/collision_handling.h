/* ============================================================================
 *  MODULE 4: COLLISION HANDLING MODULE
 *  File: collision_handling.h
 *
 *  The hash table (Module 3) resolves collisions via separate chaining.
 *  This module is dedicated to *analyzing and reporting* on that chaining:
 *  load factor, longest chain, average chain length, per-bucket
 *  distribution, and probe-count efficiency - everything needed to reason
 *  about how well the hash function is spreading real domain-name keys.
 * ==========================================================================*/

#ifndef COLLISION_HANDLING_H
#define COLLISION_HANDLING_H

#include "hash_table.h"

/* Prints load factor, collision counters, longest/average chain length,
 * average probes per lookup, and a sample djb2 vs FNV-1a comparison.      */
void collision_print_stats(HashTable *ht);

/* Prints an ASCII bar-chart of chain lengths for the first N buckets so
 * collisions/clustering can be visually inspected.                        */
void collision_print_distribution(HashTable *ht, int max_buckets_to_show);

/* Returns 1 if the table's chaining looks healthy (longest chain within a
 * reasonable multiple of the average), 0 otherwise. Used by the Testing &
 * Validation module (Module 8) as an automated sanity check.              */
int collision_health_check(HashTable *ht);

#endif /* COLLISION_HANDLING_H */
