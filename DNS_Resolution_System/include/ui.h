/* ============================================================================
 *  MODULE 1: USER INTERFACE MODULE
 *  File: ui.h
 *
 *  Every function the person at the keyboard actually sees: the menu,
 *  interactive add/delete/resolve prompts, and the record listing screen.
 *  Delegates all real work to the other modules; this layer only handles
 *  presentation and input collection (with Module 8 validation applied).
 * ==========================================================================*/

#ifndef UI_H
#define UI_H

#include "hash_table.h"
#include "dns_cache.h"

void ui_print_menu(void);
void ui_print_banner(void);

void ui_add_record_interactive(HashTable **ht);
void ui_delete_record_interactive(HashTable *ht);
void ui_resolve_interactive(HashTable **ht, DNSCache *cache);
void ui_print_all_records(HashTable *ht);

#endif /* UI_H */
