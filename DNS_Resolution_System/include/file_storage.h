/* ============================================================================
 *  MODULE 6: FILE STORAGE MODULE
 *  File: file_storage.h
 *
 *  Persists the authoritative zone table to disk and reloads it, similar
 *  to how a real DNS server reads/writes a zone file. Format is a simple
 *  CSV:  domain,type,ttl,ip1,ip2,ip3,ip4
 * ==========================================================================*/

#ifndef FILE_STORAGE_H
#define FILE_STORAGE_H

#include "hash_table.h"

/* Writes every record currently in the table to 'filename'.
 * Returns the number of records written, or -1 on I/O error.             */
int file_storage_save(HashTable *ht, const char *filename);

/* Reads records from 'filename' and inserts them into *ht_ptr (existing
 * records with the same domain are overwritten). Returns the number of
 * records loaded, or -1 if the file could not be opened.                 */
int file_storage_load(HashTable **ht_ptr, const char *filename);

#endif /* FILE_STORAGE_H */
