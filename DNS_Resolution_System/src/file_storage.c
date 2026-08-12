/* ============================================================================
 *  MODULE 6: FILE STORAGE MODULE
 *  File: file_storage.c
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/file_storage.h"
#include "../include/logger.h"

int file_storage_save(HashTable *ht, const char *filename) {
    FILE *fp = fopen(filename, "w");
    if (!fp) {
        log_message(LOG_ERROR, "Could not open '%s' for writing", filename);
        return -1;
    }

    fprintf(fp, "# domain,type,ttl,ip1,ip2,ip3,ip4\n");
    int written = 0;
    for (int i = 0; i < ht->capacity; i++) {
        HashNode *node = ht->buckets[i];
        while (node) {
            DNSRecord *r = &node->record;
            fprintf(fp, "%s,%s,%u", node->key, record_type_name(r->type), r->ttl);
            for (int j = 0; j < r->ip_count; j++) fprintf(fp, ",%s", r->ips[j]);
            for (int j = r->ip_count; j < MAX_IPS_PER_DOMAIN; j++) fprintf(fp, ",");
            fprintf(fp, "\n");
            written++;
            node = node->next;
        }
    }

    fclose(fp);
    log_message(LOG_INFO, "Saved %d records to '%s'", written, filename);
    return written;
}

/* Simple CSV field splitter - not fully RFC 4180 compliant (no quoted
 * fields with embedded commas), which is fine for domain/IP style data. */
static int split_csv(char *line, char *fields[], int max_fields) {
    int count = 0;
    char *tok = strtok(line, ",");
    while (tok && count < max_fields) {
        fields[count++] = tok;
        tok = strtok(NULL, ",");
    }
    return count;
}

int file_storage_load(HashTable **ht_ptr, const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        log_message(LOG_WARN, "Could not open '%s' for reading", filename);
        return -1;
    }

    char line[512];
    int loaded = 0;

    while (fgets(line, sizeof(line), fp)) {
        /* strip newline */
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') continue; /* skip blanks/comments */

        char *fields[7] = {0};
        int n = split_csv(line, fields, 7);
        if (n < 3) continue; /* malformed row - skip */

        const char *domain = fields[0];
        RecordType type = parse_record_type(fields[1]);
        unsigned int ttl = (unsigned int)atoi(fields[2]);
        const char *ip1 = n > 3 && fields[3][0] ? fields[3] : NULL;
        const char *ip2 = n > 4 && fields[4][0] ? fields[4] : NULL;
        const char *ip3 = n > 5 && fields[5][0] ? fields[5] : NULL;
        const char *ip4 = n > 6 && fields[6][0] ? fields[6] : NULL;

        DNSRecord r = make_record(type, ttl, ip1, ip2, ip3, ip4);
        ht_insert(ht_ptr, domain, r, 1);
        loaded++;
    }

    fclose(fp);
    log_message(LOG_INFO, "Loaded %d records from '%s'", loaded, filename);
    return loaded;
}
