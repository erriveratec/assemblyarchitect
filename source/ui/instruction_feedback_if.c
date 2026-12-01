#include "ui/instruction_feedback_if.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw_dw.h"
#include "gameplay/operand_feedback_of.h"
#include "localization_l10n.h"
#include "mouse_ms.h"
#include "text_tx.h"

typedef struct ifb_entry_t {
	const of_definition_t *definition;
	tx_styled_text_t *message;
} ifb_entry_t;

typedef struct ifb_assets_t {
	of_repository_t *repository;
	ifb_entry_t *entries;
	size_t entry_count;
	texture_t *header;
} ifb_assets_t;

typedef struct ifb_state_t {
	ifb_assets_t assets;
	char *english_path;
	char *spanish_path;
	ifb_entry_t *active_entry;
	ce_operand_feedback_id_t active_id;
	uint64_t asset_revision;
	uint64_t failed_revision;
	bool active;
} ifb_state_t;

static ifb_state_t g_feedback;

static tx_text_box_options_t ifb_text_box_options(
	const of_definition_t *definition)
{
	return (tx_text_box_options_t){
		.position = definition->box,
		.large_box = definition->large_box,
		.large_text = definition->large_text
	};
}

static char *ifb_copy_path(const char *path)
{
	if (path == NULL || path[0] == '\0') return NULL;
	size_t length = strlen(path);
	char *copy = malloc(length + 1);
	if (copy != NULL) memcpy(copy, path, length + 1);
	return copy;
}

static void ifb_destroy_assets(ifb_assets_t *assets)
{
	if (assets == NULL) return;
	if (assets->entries != NULL) {
		for (size_t index = 0; index < assets->entry_count; index++) {
			tx_free_styled_text(assets->entries[index].message);
		}
	}
	free(assets->entries);
	dw_free_texture(assets->header);
	of_destroy(assets->repository);
	memset(assets, 0, sizeof(*assets));
}

static ifb_entry_t *ifb_find_entry(
	ifb_assets_t *assets, ce_operand_feedback_id_t diagnostic_id)
{
	const of_definition_t *definition =
		of_resolve(assets->repository, diagnostic_id);
	if (definition == NULL) return NULL;
	for (size_t index = 0; index < assets->entry_count; index++) {
		if (assets->entries[index].definition == definition) {
			return &assets->entries[index];
		}
	}
	return NULL;
}

static bool ifb_build_assets(
	l10n_language_t language, const char *english_path,
	const char *spanish_path, ifb_assets_t *assets,
	char *error, size_t error_size)
{
	if (assets == NULL || l10n_language_code(language) == NULL) {
		snprintf(error, error_size, "invalid feedback language or output");
		return false;
	}
	l10n_result_t heading = l10n_lookup_key_for_language(
		language, L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING);
	if ((heading.status != L10N_OK && heading.status != L10N_FALLBACK) ||
	    heading.text == NULL || heading.text[0] == '\0') {
		snprintf(error, error_size, "localized feedback heading is unavailable");
		return false;
	}

	of_repository_t *english = of_load_file(
		english_path, error, error_size);
	if (english == NULL) return false;
	of_repository_t *spanish = of_load_file(
		spanish_path, error, error_size);
	if (spanish == NULL) {
		of_destroy(english);
		return false;
	}
	if (!of_validate_parity(english, spanish, error, error_size)) {
		of_destroy(english);
		of_destroy(spanish);
		return false;
	}

	assets->repository = language == L10N_ENGLISH ? english : spanish;
	of_destroy(language == L10N_ENGLISH ? spanish : english);
	assets->entry_count = of_definition_count(assets->repository);
	if (assets->entry_count == 0 ||
	    assets->entry_count > SIZE_MAX / sizeof(*assets->entries)) {
		snprintf(error, error_size, "feedback definition count is invalid");
		ifb_destroy_assets(assets);
		return false;
	}
	assets->entries = calloc(assets->entry_count, sizeof(*assets->entries));
	if (assets->entries == NULL) {
		snprintf(error, error_size, "feedback entry allocation failed");
		ifb_destroy_assets(assets);
		return false;
	}
	for (size_t index = 0; index < assets->entry_count; index++) {
		const of_definition_t *definition =
			of_definition_at(assets->repository, index);
		if (definition == NULL) {
			snprintf(error, error_size, "feedback definition lookup failed");
			ifb_destroy_assets(assets);
			return false;
		}
		tx_text_box_options_t options = ifb_text_box_options(definition);
		tx_text_layout_info_t layout = {0};
		tx_styled_text_t *message = tx_create_styled_text_box_message(
			&options, definition->text, &layout);
		if (message == NULL || layout.overflowed) {
			snprintf(error, error_size,
			         "section '%s' text %s (requires %d rows, box supports %d)",
			         definition->name,
			         message == NULL ? "could not be rendered" : "exceeds its box",
			         layout.required_rows, layout.visible_rows);
			tx_free_styled_text(message);
			ifb_destroy_assets(assets);
			return false;
		}
		assets->entries[index] = (ifb_entry_t){
			.definition = definition,
			.message = message
		};
	}
	assets->header = dw_create_text_tex(heading.text, C_GREY);
	if (assets->header == NULL) {
		snprintf(error, error_size, "localized feedback heading could not be rendered");
		ifb_destroy_assets(assets);
		return false;
	}
	return true;
}

static bool ifb_replace_assets(ifb_assets_t *replacement)
{
	if (g_feedback.active) {
		ifb_entry_t *active = ifb_find_entry(
			replacement, g_feedback.active_id);
		if (active == NULL) return false;
		g_feedback.active_entry = active;
	}
	ifb_assets_t previous = g_feedback.assets;
	g_feedback.assets = *replacement;
	memset(replacement, 0, sizeof(*replacement));
	ifb_destroy_assets(&previous);
	return true;
}

static bool ifb_refresh_shared_messages(bool retry_failed_revision)
{
	if (tx_refresh_global_msgs(retry_failed_revision)) return true;
	fprintf(stderr, "Instruction Feedback refresh: shared dismissal hint unavailable\n");
	return false;
}

static bool ifb_refresh(bool retry_failed_revision)
{
	uint64_t revision = l10n_revision();
	if (revision == 0 || g_feedback.assets.repository == NULL) {
		return false;
	}
	if (revision == g_feedback.asset_revision) return true;
	if (!retry_failed_revision && revision == g_feedback.failed_revision) {
		return false;
	}
	g_feedback.failed_revision = revision;
	ifb_assets_t replacement = {0};
	char error[512];
	if (!ifb_build_assets(l10n_current_language(),
	                      g_feedback.english_path,
	                      g_feedback.spanish_path,
	                      &replacement, error, sizeof(error))) {
		fprintf(stderr, "Instruction Feedback refresh: %s\n", error);
		return false;
	}
	if (g_feedback.active &&
	    ifb_find_entry(&replacement, g_feedback.active_id) == NULL) {
		ifb_destroy_assets(&replacement);
		fprintf(stderr, "Instruction Feedback refresh lost the active diagnostic\n");
		return false;
	}
	if (!ifb_refresh_shared_messages(retry_failed_revision)) {
		ifb_destroy_assets(&replacement);
		return false;
	}
	if (!ifb_replace_assets(&replacement)) {
		ifb_destroy_assets(&replacement);
		fprintf(stderr, "Instruction Feedback refresh lost the active diagnostic\n");
		return false;
	}
	g_feedback.asset_revision = revision;
	g_feedback.failed_revision = 0;
	return true;
}

void ifb_destroy(void)
{
	ifb_destroy_assets(&g_feedback.assets);
	free(g_feedback.english_path);
	free(g_feedback.spanish_path);
	memset(&g_feedback, 0, sizeof(g_feedback));
}

bool ifb_init(const char *english_path, const char *spanish_path)
{
	uint64_t revision = l10n_revision();
	l10n_language_t language = l10n_current_language();
	if (revision == 0 || l10n_language_code(language) == NULL) {
		fprintf(stderr, "Instruction Feedback requires initialized localization\n");
		return false;
	}
	char *english_copy = ifb_copy_path(english_path);
	char *spanish_copy = ifb_copy_path(spanish_path);
	if (english_copy == NULL || spanish_copy == NULL) {
		free(english_copy);
		free(spanish_copy);
		fprintf(stderr, "Instruction Feedback configuration paths are invalid\n");
		return false;
	}
	if (revision == g_feedback.asset_revision &&
	    g_feedback.assets.repository != NULL &&
	    strcmp(english_copy, g_feedback.english_path) == 0 &&
	    strcmp(spanish_copy, g_feedback.spanish_path) == 0) {
		free(english_copy);
		free(spanish_copy);
		return true;
	}
	ifb_assets_t replacement = {0};
	char error[512];
	if (!ifb_build_assets(language, english_copy, spanish_copy,
	                      &replacement, error, sizeof(error))) {
		free(english_copy);
		free(spanish_copy);
		fprintf(stderr, "Instruction Feedback configuration: %s\n", error);
		return false;
	}
	if (g_feedback.active &&
	    ifb_find_entry(&replacement, g_feedback.active_id) == NULL) {
		ifb_destroy_assets(&replacement);
		free(english_copy);
		free(spanish_copy);
		fprintf(stderr, "Instruction Feedback reinitialization lost the active diagnostic\n");
		return false;
	}
	if (!ifb_refresh_shared_messages(true)) {
		ifb_destroy_assets(&replacement);
		free(english_copy);
		free(spanish_copy);
		return false;
	}
	if (!ifb_replace_assets(&replacement)) {
		ifb_destroy_assets(&replacement);
		free(english_copy);
		free(spanish_copy);
		fprintf(stderr, "Instruction Feedback reinitialization lost the active diagnostic\n");
		return false;
	}
	free(g_feedback.english_path);
	free(g_feedback.spanish_path);
	g_feedback.english_path = english_copy;
	g_feedback.spanish_path = spanish_copy;
	g_feedback.asset_revision = revision;
	g_feedback.failed_revision = 0;
	return true;
}

bool ifb_open(const ce_diagnostic_t *diagnostic)
{
	if (diagnostic == NULL ||
	    diagnostic->feedback_id == CE_OPERAND_FEEDBACK_NONE ||
	    g_feedback.assets.repository == NULL) {
		return false;
	}
	(void)ifb_refresh(true);
	if (g_feedback.active) return true;
	g_feedback.active_entry = ifb_find_entry(
		&g_feedback.assets, diagnostic->feedback_id);
	if (g_feedback.active_entry == NULL) return false;
	g_feedback.active_id = diagnostic->feedback_id;
	g_feedback.active = true;
	ms_consume_pointer_input(true);
	return true;
}

bool ifb_is_active(void)
{
	return g_feedback.active;
}

bool ifb_update(bool input_enabled)
{
	if (g_feedback.active) {
		(void)ifb_refresh(false);
	}
	if (!g_feedback.active || !input_enabled) {
		return false;
	}
	bool dismiss = ms_left_pressed();
	ms_consume_pointer_input(dismiss);
	if (dismiss) {
		g_feedback.active = false;
		g_feedback.active_entry = NULL;
		g_feedback.active_id = CE_OPERAND_FEEDBACK_NONE;
	}
	return true;
}

void ifb_draw(void)
{
	if (!g_feedback.active) return;
	(void)ifb_refresh(false);
	if (g_feedback.active_entry == NULL) return;
	const of_definition_t *definition = g_feedback.active_entry->definition;
	tx_text_box_options_t options = ifb_text_box_options(definition);
	tx_draw_styled_text_box_message_with_header(
		&options, g_feedback.active_entry->message, g_feedback.assets.header);
	if (definition->dismiss == OF_DISMISS_MOUSE_PRESS) {
		tx_bottom_msg(&options, TX_MSG_CLICKANY);
	}
}
