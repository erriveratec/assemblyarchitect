#ifndef TUTORIAL_TR_INTERNAL_H
#define TUTORIAL_TR_INTERNAL_H

#include <stdbool.h>
#include <stdio.h>
#include "text_tx.h"

bool tr_parse_highlights(char *text, int *targets);

#ifdef TR_TUTORIAL_TESTING
struct tutorial_step_t;
bool tr_load_tutorial_stream_for_testing(FILE *file, const char *fixture_name);
tx_text_box_options_t tr_get_text_box_options_for_testing(
	const struct tutorial_step_t *step);
unsigned int tr_get_parse_count_for_testing(void);
typedef tx_styled_text_t *(*tr_text_factory_t)(
	const tx_text_box_options_t *options, const char *text,
	tx_text_layout_info_t *layout);
typedef texture_array_t *(*tr_hint_factory_t)(l10n_language_t language);
typedef struct tr_presentation_free_counts_t {
	unsigned int messages;
	unsigned int headers;
	unsigned int hints;
} tr_presentation_free_counts_t;
void tr_set_text_factories_for_testing(
	tr_text_factory_t text_factory, tr_hint_factory_t hint_factory);
void tr_reset_presentation_free_counts_for_testing(void);
tr_presentation_free_counts_t tr_get_presentation_free_counts_for_testing(void);
#endif

#endif
