#ifndef LEVEL_TEXT_LT_H
#define LEVEL_TEXT_LT_H

#include <stdbool.h>
#include <stdio.h>

#include "localization_l10n.h"

enum { LT_IMPLEMENTED_LEVEL_COUNT = 16 };

typedef struct lt_level_text_t {
	const char *hover_message;
	const char *challenge;
} lt_level_text_t;

bool lt_init(const char *english_path, const char *spanish_path);
void lt_shutdown(void);
/* Copies borrowed string pointers valid until lt_shutdown() into text. */
bool lt_get(int level_id, l10n_language_t language, lt_level_text_t *text);
bool lt_validate_files(const char *english_path, const char *spanish_path,
                       FILE *diagnostics);

#ifdef LEVEL_TEXT_TESTING
void lt_fail_allocation_after_for_testing(size_t successful_allocations);
#endif

#endif
