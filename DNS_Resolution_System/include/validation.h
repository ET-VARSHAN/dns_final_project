/* ============================================================================
 *  MODULE 8: TESTING & VALIDATION MODULE
 *  File: validation.h
 *
 *  Two responsibilities:
 *    1. Input validation helpers used by the UI module before data ever
 *       reaches the hash table (domain names, IPv4 addresses, TTLs).
 *    2. A small self-contained automated test suite that exercises the
 *       hash table, collision handling, and cache modules and reports
 *       PASS/FAIL, so correctness can be checked without manual clicking.
 * ==========================================================================*/

#ifndef VALIDATION_H
#define VALIDATION_H

#include "hash_table.h"
#include "dns_cache.h"

/* Returns 1 if 'domain' is a plausible domain name (non-empty, reasonable
 * length, only letters/digits/hyphen/dot, doesn't start/end with '.'/'-').*/
int validate_domain_name(const char *domain);

/* Returns 1 if 'ip' looks like a valid dotted-quad IPv4 address. Loose
 * check by design - CNAME targets / MX hosts / TXT text are exempt.      */
int validate_ipv4(const char *ip);

/* Returns 1 if the string parses to a TTL in [1, 604800] seconds (1 week
 * cap), which is a sane range for demo/lab purposes.                     */
int validate_ttl_string(const char *ttl_str, unsigned int *out_ttl);

/* Runs the automated regression suite against a scratch hash table and
 * cache (does not touch the caller's live data). Prints a PASS/FAIL
 * report per test plus a summary line, and returns the number of
 * failures (0 == everything passed).                                     */
int run_self_tests(void);

#endif /* VALIDATION_H */
