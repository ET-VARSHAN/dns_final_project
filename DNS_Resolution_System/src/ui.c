/* ============================================================================
 *  MODULE 1: USER INTERFACE MODULE
 *  File: ui.c
 * ==========================================================================*/

#include <stdio.h>
#include <string.h>
#include "../include/ui.h"
#include "../include/validation.h"
#include "../include/resolver.h"
#include "../include/logger.h"

#define UI_WIDTH 68

static void ui_hline(const char *left, const char *fill, const char *right) {
    printf("%s", left);
    for (int i = 0; i < UI_WIDTH; i++) printf("%s", fill);
    printf("%s\n", right);
}

void ui_print_banner(void) {
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════════════╗\n");
    printf("║           D N S   R E S O L U T I O N   S Y S T E M                ║\n");
    printf("║        Hash-Table Fast Lookup  •  TTL/LRU Cache  •  Zone Store      ║\n");
    printf("╚══════════════════════════════════════════════════════════════════╝\n");
}

static void ui_section(const char *label) {
    printf("  -- %s ", label);
    int printed = 5 + (int)strlen(label);
    for (int i = printed; i < UI_WIDTH; i++) putchar('-');
    printf("\n");
}

void ui_print_menu(void) {
    printf("\n");
    ui_hline("+", "-", "+");
    printf("|  DNS RESOLUTION SYSTEM - MAIN MENU\n");
    ui_hline("+", "-", "+");

    ui_section("Resolve");
    printf("   1) Resolve a domain (cache + authoritative lookup)\n");

    ui_section("Record Management");
    printf("   2) Add / update a DNS record\n");
    printf("   3) Delete a DNS record\n");
    printf("   4) List all zone records\n");

    ui_section("Diagnostics & Cache");
    printf("   5) Show hash table statistics\n");
    printf("   6) Show bucket distribution\n");
    printf("   7) Show resolver cache (LRU + TTL)\n");
    printf("   8) Purge expired cache entries\n");

    ui_section("Load & Performance Testing");
    printf("   9) Bulk-generate synthetic records (stress test)\n");
    printf("  10) Run performance benchmark\n");

    ui_section("Demo Data");
    printf("  11) Reseed real-world demo records\n");
    printf("  12) Batch resolve demo domains (real-world mapping demo)\n");

    ui_section("Persistence");
    printf("  13) Save zone to file\n");
    printf("  14) Load zone from file\n");

    ui_section("Automated Testing");
    printf("  15) Run automated self-tests\n");

    ui_section("Concurrency Benchmark");
    printf("  16) Run concurrent benchmark (multi-worker)\n");

    printf("\n   0) Exit\n");
    ui_hline("+", "-", "+");
    printf(" Select an option: ");
}

void ui_add_record_interactive(HashTable **ht) {
    char domain[MAX_DOMAIN_LEN];
    char type_str[MAX_RECORD_TYPE_LEN];
    char ip1[MAX_IP_LEN], ip2[MAX_IP_LEN];
    char ttl_str[16];

    printf("Enter domain name: ");
    safe_read_line(domain, sizeof(domain));
    if (!validate_domain_name(domain)) {
        printf("Invalid domain name (need something like 'example.com').\n");
        return;
    }

    printf("Enter record type (A/AAAA/CNAME/MX/NS/TXT): ");
    safe_read_line(type_str, sizeof(type_str));
    RecordType type = parse_record_type(type_str);
    if (type == REC_UNKNOWN) { printf("Unknown record type.\n"); return; }

    printf("Enter primary value (IP address / target / text): ");
    safe_read_line(ip1, sizeof(ip1));
    if (strlen(ip1) == 0) { printf("Primary value cannot be empty.\n"); return; }
    if (type == REC_A && !validate_ipv4(ip1)) {
        printf("Warning: '%s' does not look like a valid IPv4 address, "
               "storing it anyway.\n", ip1);
    }

    printf("Enter secondary IP (optional, for CDN-style multi-IP, or leave blank): ");
    safe_read_line(ip2, sizeof(ip2));

    printf("Enter TTL in seconds (default %d): ", DEFAULT_TTL_SECONDS);
    safe_read_line(ttl_str, sizeof(ttl_str));
    unsigned int ttl = DEFAULT_TTL_SECONDS;
    if (strlen(ttl_str) > 0 && !validate_ttl_string(ttl_str, &ttl)) {
        printf("Invalid TTL, using default of %d seconds.\n", DEFAULT_TTL_SECONDS);
        ttl = DEFAULT_TTL_SECONDS;
    }

    DNSRecord record = make_record(type, ttl, ip1,
                                    strlen(ip2) > 0 ? ip2 : NULL, NULL, NULL);
    ht_insert(ht, domain, record, 1);
    printf("Record for '%s' inserted/updated successfully.\n", domain);
}

void ui_delete_record_interactive(HashTable *ht) {
    char domain[MAX_DOMAIN_LEN];
    printf("Enter domain name to delete: ");
    safe_read_line(domain, sizeof(domain));
    if (ht_delete(ht, domain)) {
        printf("Record for '%s' deleted.\n", domain);
    } else {
        printf("Record for '%s' not found.\n", domain);
    }
}

void ui_resolve_interactive(HashTable **ht, DNSCache *cache) {
    char domain[MAX_DOMAIN_LEN];
    printf("Enter domain name to resolve: ");
    safe_read_line(domain, sizeof(domain));
    if (strlen(domain) == 0) { printf("Domain cannot be empty.\n"); return; }
    resolve_domain(ht, cache, domain, 1);
}

void ui_print_all_records(HashTable *ht) {
    printf("\n---------------------------- ALL ZONE RECORDS ----------------------------\n");
    printf("  %-28s %-6s %-6s %s\n", "Domain", "Type", "TTL", "Value(s)");
    int shown = 0;
    for (int i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            printf("  %-28s %-6s %-6u ", node->key,
                   record_type_name(node->record.type), node->record.ttl);
            for (int j = 0; j < node->record.ip_count; j++) {
                printf("%s%s", node->record.ips[j],
                       (j < node->record.ip_count - 1) ? ", " : "");
            }
            printf("\n");
            shown++;
            node = node->next;
        }
    }
    if (shown == 0) printf("  (no records)\n");
    printf("  Total records: %d\n", shown);
    printf("----------------------------------------------------------------------------\n");
}
