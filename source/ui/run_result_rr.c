#include <stdbool.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include "ui/run_result_rr.h"
#include "ui/run_result_rr_internal.h"
#include "game_mechanics_mc.h"
#include "dimensions_dm.h"
#include "draw_dw.h"
#include "localization_l10n.h"
#include "text_tx.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "media/audio_au.h"
#include "mouse_ms.h"

typedef struct rr_operation_mapping_t {
	l10n_key_t message_key;
	bool success;
	/* Neither success nor a program fault: neutral heading, no status. */
	bool inconclusive;
	/* Offers Inspect in the second button slot instead of Continue. */
	bool inspectable;
} rr_operation_mapping_t;

typedef struct rr_assets_t {
	tx_styled_text_t *messages[OPERATION_MAX];
	texture_t *completed_heading;
	texture_t *failed_heading;
	texture_t *inconclusive_heading;
	iface_btn_t *back_button;
	iface_btn_t *continue_button;
	iface_btn_t *inspect_button;
} rr_assets_t;

static const rr_operation_mapping_t g_operation_mapping[OPERATION_MAX] = {
	[NO_OPERATION] = {.message_key = L10N_KEY_COUNT},
	[INPUT_BUFFER_EMPTY] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY
	},
	[REG_VALUE_INVALID] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED
	},
	[FLAG_VALUE_INVALID] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED
	},
	[INVALID_OUTPUT_VALUE] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT
	},
	[UNPROCESSED_IB_VALUES] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED
	},
	[EXCEEDS_CODE_LIMIT] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED
	},
	[OUTPUT_BUFFER_INCOMPLETE] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE
	},
	[MC_WIN] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_SUCCESS,
		.success = true
	},
	[VALIDATION_FAILED] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED,
		.inspectable = true
	},
	[VALIDATION_UNAVAILABLE] = {
		.message_key = L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE,
		.inconclusive = true
	}
};

_Static_assert(sizeof(g_operation_mapping) / sizeof(g_operation_mapping[0]) ==
	OPERATION_MAX, "run-result mapping and operation IDs differ");

static rr_assets_t g_result_assets;
static int g_presented_operation_id = NO_OPERATION;
static bool g_result_sound_played;
static bool g_initialized;
static uint64_t g_asset_revision;
static uint64_t g_failed_revision;

typedef enum run_result_box_size_t {
	RUN_RESULT_BOX_STANDARD = 0,
	RUN_RESULT_BOX_LARGE,
	RUN_RESULT_BOX_CUSTOM
} run_result_box_size_t;

typedef struct run_result_layout_config_t {
	run_result_box_size_t size;
	enum text_box_positions position;
	int custom_width;
	int custom_height;
	int vertical_offset;
	int button_gap;
	int message_button_gap;
	int bottom_padding;
} run_result_layout_config_t;

typedef struct run_result_layout_t {
	SDL_Rect box;
	SDL_Rect content;
	SDL_Rect message;
	SDL_Rect back_button;
	SDL_Rect continue_button;
	int text_height;
} run_result_layout_t;

/*
 * Resolve this configuration once during application initialization. Changing
 * modes requires restart; runtime changes would rebuild wrapped text textures
 * and reinitialize dependent arrows.
 */
static const run_result_layout_config_t g_run_result_layout_config = {
	.size = RUN_RESULT_BOX_LARGE,
	.position = TX_CENTER_BOX,
	.custom_width = 900,
	.custom_height = 520,
	.vertical_offset = -30,
	.button_gap = 30,
	.message_button_gap = 15,
	.bottom_padding = 24
};

static run_result_layout_t g_failure_layout;
static run_result_layout_t g_success_layout;
static bool g_layout_resolved;

static bool rr_rect_contains(SDL_Rect outer, SDL_Rect inner)
{
	if (outer.w <= 0 || outer.h <= 0 || inner.w <= 0 || inner.h <= 0) {
		return false;
	}
	int64_t outer_right = (int64_t)outer.x + outer.w;
	int64_t outer_bottom = (int64_t)outer.y + outer.h;
	int64_t inner_right = (int64_t)inner.x + inner.w;
	int64_t inner_bottom = (int64_t)inner.y + inner.h;
	return inner.x >= outer.x && inner.y >= outer.y &&
	       inner_right <= outer_right && inner_bottom <= outer_bottom;
}

static bool rr_rects_overlap(SDL_Rect first, SDL_Rect second)
{
	if (first.w <= 0 || first.h <= 0 || second.w <= 0 || second.h <= 0) {
		return false;
	}
	return (int64_t)first.x < (int64_t)second.x + second.w &&
	       (int64_t)second.x < (int64_t)first.x + first.w &&
	       (int64_t)first.y < (int64_t)second.y + second.h &&
	       (int64_t)second.y < (int64_t)first.y + first.h;
}

static bool rr_get_layout_for_size(run_result_box_size_t size,
								   bool success,
								   run_result_layout_t *layout,
								   const char **failure_reason)
{
	if (failure_reason != NULL) {
		*failure_reason = "unable to resolve the configured text-box position";
	}
	if (layout == NULL) {
		return false;
	}

	tx_text_box_options_t options = {
		.position = g_run_result_layout_config.position,
		.large_box = size == RUN_RESULT_BOX_LARGE,
		.large_text = false
	};
	SDL_Rect base_box;
	int text_height = 0;
	if (!tx_get_text_box_rects(&options, &base_box, NULL,
	                           &text_height)) {
		return false;
	}

	SDL_Rect box = base_box;
	if (size == RUN_RESULT_BOX_CUSTOM) {
		if (g_run_result_layout_config.custom_width <= 0) {
			if (failure_reason != NULL) *failure_reason = "width must be positive";
			return false;
		}
		if (g_run_result_layout_config.custom_height <= 0) {
			if (failure_reason != NULL) *failure_reason = "height must be positive";
			return false;
		}
		int width = g_run_result_layout_config.custom_width;
		int height = g_run_result_layout_config.custom_height;
		int logical_width = dm_get_logical_width();
		int logical_height = dm_get_logical_height();
		if (width <= 0) {
			if (failure_reason != NULL) *failure_reason = "width must be positive";
			return false;
		}
		if (height <= 0) {
			if (failure_reason != NULL) *failure_reason = "height must be positive";
			return false;
		}
		int margin = 16;
		if (logical_width <= 2 * margin || width > logical_width - 2 * margin) {
			if (failure_reason != NULL) *failure_reason = "width exceeds the usable screen width";
			return false;
		}
		if (logical_height <= 2 * margin || height > logical_height - 2 * margin) {
			if (failure_reason != NULL) *failure_reason = "height exceeds the usable screen height";
			return false;
		}
		int center_x = base_box.x + base_box.w / 2;
		int center_y = base_box.y + base_box.h / 2;
		box.w = width;
		box.h = height;
		box.x = center_x - width / 2;
		box.y = center_y - height / 2;
	}
	int64_t offset_y = (int64_t)box.y +
				   g_run_result_layout_config.vertical_offset;
	if (offset_y < INT_MIN || offset_y > INT_MAX) {
		if (failure_reason != NULL) *failure_reason =
			"vertical offset exceeds supported coordinates";
		return false;
	}
	box.y = (int)offset_y;
	int safe_margin = 16;
	int64_t box_right = (int64_t)box.x + box.w;
	int64_t box_bottom = (int64_t)box.y + box.h;
	if (box.x < safe_margin ||
	    box_right > (int64_t)dm_get_logical_width() - safe_margin) {
		if (failure_reason != NULL) *failure_reason =
			"final box exceeds the screen safe width";
		return false;
	}
	if (box.y < safe_margin ||
	    box_bottom > (int64_t)dm_get_logical_height() - safe_margin) {
		if (failure_reason != NULL) *failure_reason =
			"vertical offset moves the final box outside the screen safe area";
		return false;
	}

	SDL_Rect content = dw_get_iface_content_box(box);
	if (content.w <= 0 || content.h <= 0 ||
	    !rr_rect_contains(box, content)) {
		if (failure_reason != NULL) *failure_reason =
			"content rectangle is outside the box or has no usable area";
		return false;
	}
	SDL_Rect button_size = bt_get_modal_button_size();
	int gap = g_run_result_layout_config.button_gap;
	int message_gap = g_run_result_layout_config.message_button_gap;
	int bottom_padding = g_run_result_layout_config.bottom_padding;
	if (button_size.w <= 0 || button_size.h <= 0) {
		if (failure_reason != NULL) *failure_reason =
			"modal button dimensions must be positive";
		return false;
	}
	if (gap < 0) {
		if (failure_reason != NULL) *failure_reason =
			"success button gap must not be negative";
		return false;
	}
	if (bottom_padding < 0) {
		if (failure_reason != NULL) *failure_reason =
			"bottom padding must not be negative";
		return false;
	}
	int button_width = button_size.w;
	if (success) {
		int max_button_width = (content.w - gap) / 2;
		if (size == RUN_RESULT_BOX_CUSTOM && max_button_width < button_width) {
			if (failure_reason != NULL) *failure_reason =
				"success button group exceeds content width";
			return false;
		}
		if (max_button_width < button_width) {
			button_width = max_button_width;
		}
	} else if (content.w < button_width) {
		button_width = content.w;
	}

	int64_t reserved_height = (int64_t)button_size.h + message_gap +
	                          bottom_padding;
	int64_t message_height = (int64_t)content.h - reserved_height;
	if (button_width <= 0) {
		if (failure_reason != NULL) *failure_reason =
			"button row has no usable width";
		return false;
	}
	if (message_gap < 0 || message_height <= 0 ||
	    message_height < text_height) {
		if (failure_reason != NULL) *failure_reason =
			"message area cannot fit one line above the button row";
		return false;
	}

	if (message_height > INT_MAX) {
		if (failure_reason != NULL) *failure_reason =
			"message rectangle height exceeds supported dimensions";
		return false;
	}
	SDL_Rect back_button = {
		.x = content.x + (content.w - button_width) / 2,
		.y = content.y + content.h - button_size.h - bottom_padding,
		.w = button_width,
		.h = button_size.h
	};
	SDL_Rect continue_button = back_button;
	if (success) {
		int group_width = 2 * button_width + gap;
		int group_x = content.x + (content.w - group_width) / 2;
		back_button.x = group_x;
		continue_button.x = group_x + button_width + gap;
	}

	run_result_layout_t computed_layout = {
		.box = box,
		.content = content,
		.message = {
			.x = content.x,
			.y = content.y,
			.w = content.w,
			.h = (int)message_height
		},
		.back_button = back_button,
		.continue_button = continue_button,
		.text_height = text_height
	};
	if (!rr_rect_contains(computed_layout.content, computed_layout.message)) {
		if (failure_reason != NULL) *failure_reason =
			"message rectangle is outside the content area";
		return false;
	}
	if (!rr_rect_contains(computed_layout.content,
	                      computed_layout.back_button)) {
		if (failure_reason != NULL) *failure_reason = success ?
			"success Back button is outside the content area" :
			"failure Back button is outside the content area";
		return false;
	}
	int expected_button_y = content.y + content.h - button_size.h - bottom_padding;
	if (computed_layout.back_button.y != expected_button_y) {
		if (failure_reason != NULL) *failure_reason =
			"Back button does not respect bottom padding";
		return false;
	}
	if (rr_rects_overlap(computed_layout.message, computed_layout.back_button)) {
		if (failure_reason != NULL) *failure_reason =
			success ? "success Back button overlaps message area" :
			"failure Back button overlaps message area";
		return false;
	}
	if (!success) {
		int centered_x = content.x + (content.w - computed_layout.back_button.w) / 2;
		if (computed_layout.back_button.x != centered_x) {
			if (failure_reason != NULL) *failure_reason =
				"failure Back button is not horizontally centered";
			return false;
		}
	} else {
		if (!rr_rect_contains(computed_layout.content,
		                      computed_layout.continue_button)) {
			if (failure_reason != NULL) *failure_reason =
				"success Continue button is outside the content area";
			return false;
		}
		int group_width = computed_layout.back_button.w + gap +
		                  computed_layout.continue_button.w;
		int group_x = content.x + (content.w - group_width) / 2;
		if (group_width > content.w || computed_layout.back_button.x != group_x ||
		    computed_layout.continue_button.x !=
		        computed_layout.back_button.x + computed_layout.back_button.w + gap) {
			if (failure_reason != NULL) *failure_reason =
				"success button group exceeds content width or is not centered";
			return false;
		}
		if (computed_layout.back_button.w != computed_layout.continue_button.w ||
		    computed_layout.back_button.h != computed_layout.continue_button.h ||
		    computed_layout.back_button.y != computed_layout.continue_button.y ||
		    computed_layout.back_button.x >= computed_layout.continue_button.x) {
			if (failure_reason != NULL) *failure_reason =
				"success buttons are not aligned as a two-button group";
			return false;
		}
		if (rr_rects_overlap(computed_layout.back_button,
		                     computed_layout.continue_button)) {
			if (failure_reason != NULL) *failure_reason =
				"success Back and Continue buttons overlap";
			return false;
		}
		if (computed_layout.continue_button.y != expected_button_y) {
			if (failure_reason != NULL) *failure_reason =
				"Continue button does not respect bottom padding";
			return false;
		}
		if (rr_rects_overlap(computed_layout.message,
		                     computed_layout.continue_button)) {
			if (failure_reason != NULL) *failure_reason =
				"success Continue button overlaps message area";
			return false;
		}
	}
	*layout = computed_layout;
	return true;
}

static bool rr_validate_layout_mode(run_result_box_size_t size,
									run_result_layout_t *failure_layout,
									run_result_layout_t *success_layout,
									const char **failure_reason)
{
	if (!rr_get_layout_for_size(size, false, failure_layout, failure_reason) ||
	    !rr_get_layout_for_size(size, true, success_layout, failure_reason)) {
		return false;
	}
	return true;
}

static bool rr_resolve_layout(void)
{
	const char *failure_reason = NULL;
	run_result_box_size_t requested_size = g_run_result_layout_config.size;
	g_layout_resolved = false;
	if (rr_validate_layout_mode(requested_size, &g_failure_layout,
	                            &g_success_layout, &failure_reason)) {
		g_layout_resolved = true;
		return true;
	}
	if (requested_size == RUN_RESULT_BOX_LARGE) {
		fprintf(stderr, "Large Run Result layout rejected: %s\n",
		        failure_reason != NULL ? failure_reason : "unknown geometry error");
		return false;
	}

	fprintf(stderr, "Run Result %s layout rejected: %s\n",
	        requested_size == RUN_RESULT_BOX_CUSTOM ? "custom" : "standard",
	        failure_reason != NULL ? failure_reason : "unknown geometry error");
	fputs("Falling back to the large Run Result layout\n", stderr);
	if (!rr_validate_layout_mode(RUN_RESULT_BOX_LARGE, &g_failure_layout,
	                             &g_success_layout, &failure_reason)) {
		fprintf(stderr, "Large Run Result layout rejected: %s\n",
		        failure_reason != NULL ? failure_reason : "unknown geometry error");
		return false;
	}
	g_layout_resolved = true;
	return true;
}

static bool rr_get_layout(bool success, run_result_layout_t *layout)
{
	if (!g_layout_resolved || layout == NULL) {
		return false;
	}
	*layout = success ? g_success_layout : g_failure_layout;
	return true;
}

static const rr_operation_mapping_t *rr_get_operation_mapping(int operation_id)
{
	if ((unsigned)operation_id >= OPERATION_MAX) {
		return NULL;
	}
	const rr_operation_mapping_t *mapping =
		&g_operation_mapping[(unsigned)operation_id];
	return mapping->message_key == L10N_KEY_COUNT ? NULL : mapping;
}

static bool rr_is_success(int operation_id)
{
	const rr_operation_mapping_t *mapping =
		rr_get_operation_mapping(operation_id);
	return mapping != NULL && mapping->success;
}

static bool rr_is_inconclusive(int operation_id)
{
	const rr_operation_mapping_t *mapping =
		rr_get_operation_mapping(operation_id);
	return mapping != NULL && mapping->inconclusive;
}

static bool rr_is_inspectable(int operation_id)
{
	const rr_operation_mapping_t *mapping =
		rr_get_operation_mapping(operation_id);
	return mapping != NULL && mapping->inspectable;
}

/* Success and inspectable results use the two-button layout. */
static bool rr_has_second_button(int operation_id)
{
	return rr_is_success(operation_id) || rr_is_inspectable(operation_id);
}

static bool rr_is_failure(int operation_id)
{
	const rr_operation_mapping_t *mapping =
		rr_get_operation_mapping(operation_id);
	return mapping != NULL && !mapping->success;
}

bool rr_is_valid_operation(int operation_id)
{
	return rr_is_success(operation_id) || rr_is_failure(operation_id);
}

static tx_styled_text_t *rr_get_message(int operation_id)
{
	if (rr_get_operation_mapping(operation_id) == NULL) {
		return NULL;
	}
	return g_result_assets.messages[operation_id];
}

static bool rr_assign_button_rectangles(const run_result_layout_t *layout)
{
	if (layout == NULL || g_result_assets.back_button == NULL ||
	    g_result_assets.continue_button == NULL ||
	    g_result_assets.inspect_button == NULL) {
		return false;
	}
	g_result_assets.back_button->r = layout->back_button;
	g_result_assets.continue_button->r = layout->continue_button;
	g_result_assets.inspect_button->r = layout->continue_button;
	return true;
}

bool rr_get_failure_back_button_rect(SDL_Rect *button_rect)
{
	if (button_rect == NULL) {
		return false;
	}
	run_result_layout_t layout;
	if (!rr_get_layout(false, &layout)) {
		return false;
	}
	*button_rect = layout.back_button;
	return true;
}

void rr_reset_state(void)
{
	g_presented_operation_id = NO_OPERATION;
	g_result_sound_played = false;
	g_failed_revision = 0;
}

static bool rr_lookup_text(l10n_language_t language, l10n_key_t key,
	                       const char **text)
{
	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	if ((result.status != L10N_OK && result.status != L10N_FALLBACK) ||
	    result.text == NULL || result.text[0] == '\0') {
		fprintf(stderr, "Run Result localization lookup failed: %s\n",
		        l10n_key_name(key) != NULL ? l10n_key_name(key) :
		        "<invalid key>");
		return false;
	}
	*text = result.text;
	return true;
}

static bool rr_texture_fits_header(const texture_t *texture, SDL_Rect box)
{
	if (texture == NULL || texture->w <= 0 || texture->h <= 0) {
		return false;
	}
	SDL_Rect header = dw_get_iface_header_box(box);
	return header.w > 0 &&
	       (int64_t)texture->w * dw_get_h_iface_header_txt() /
		       texture->h <= header.w;
}

static bool rr_create_button(iface_btn_t **button, SDL_Rect rect,
	                         l10n_key_t key, const char *text,
	                         const iface_btn_t *previous)
{
	texture_t *label = dw_create_text_tex(text, C_WHITE);
	if (label == NULL) {
		fprintf(stderr, "Run Result button label failed: %s\n",
		        l10n_key_name(key));
		return false;
	}
	if (label->w <= 0 || label->h <= 0) {
		dw_free_texture(label);
		fprintf(stderr, "Run Result button label has invalid dimensions: %s\n",
		        l10n_key_name(key));
		return false;
	}

	iface_btn_t *replacement = bt_create_iface_btn(
		rect, label, previous != NULL ? previous->enabled : true);
	if (replacement == NULL) {
		dw_free_texture(label);
		fprintf(stderr, "Run Result button creation failed: %s\n",
		        l10n_key_name(key));
		return false;
	}
	if (previous != NULL) {
		replacement->enabled = previous->enabled;
		replacement->hovered = previous->hovered;
	}
	*button = replacement;
	return true;
}

static bool rr_build_assets(l10n_language_t language,
	                        const rr_assets_t *previous,
	                        rr_assets_t *assets)
{
	const tx_styled_text_options_t styled_options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = false,
		.body_color = C_WHITE
	};
	if (assets == NULL) {
		return false;
	}
	*assets = (rr_assets_t){0};

	for (int operation_id = INPUT_BUFFER_EMPTY;
	     operation_id < OPERATION_MAX; operation_id++) {
		const rr_operation_mapping_t *mapping =
			rr_get_operation_mapping(operation_id);
		if (mapping == NULL) {
			fprintf(stderr, "Run Result has no mapping for operation %d\n",
			        operation_id);
			return false;
		}
		const char *message_text = NULL;
		if (!rr_lookup_text(language, mapping->message_key, &message_text)) {
			return false;
		}
		run_result_layout_t layout;
		if (!rr_get_layout(mapping->success || mapping->inspectable,
		                   &layout)) {
			fprintf(stderr, "Run Result layout unavailable for operation %d\n",
			        operation_id);
			return false;
		}
		assets->messages[operation_id] = tx_create_styled_text(
			layout.message, layout.text_height, message_text,
			&styled_options, NULL);
		if (assets->messages[operation_id] == NULL) {
			fprintf(stderr, "Run Result styled message creation failed: %s\n",
			        l10n_key_name(mapping->message_key));
			return false;
		}
	}

	const char *completed_text = NULL;
	const char *failed_text = NULL;
	const char *inconclusive_text = NULL;
	const char *back_text = NULL;
	const char *continue_text = NULL;
	const char *inspect_text = NULL;
	if (!rr_lookup_text(language, L10N_KEY_RESULT_HEADING_COMPLETED,
	                    &completed_text) ||
	    !rr_lookup_text(language, L10N_KEY_RESULT_HEADING_FAILED,
	                    &failed_text) ||
	    !rr_lookup_text(language, L10N_KEY_RESULT_HEADING_INCONCLUSIVE,
	                    &inconclusive_text) ||
	    !rr_lookup_text(language, L10N_KEY_NAVIGATION_BACK, &back_text) ||
	    !rr_lookup_text(language, L10N_KEY_NAVIGATION_CONTINUE,
	                    &continue_text) ||
	    !rr_lookup_text(language, L10N_KEY_RESULT_ACTION_INSPECT,
	                    &inspect_text)) {
		return false;
	}

	assets->completed_heading = dw_create_text_tex(completed_text, C_WHITE);
	if (!rr_texture_fits_header(assets->completed_heading,
	                            g_success_layout.box)) {
		fprintf(stderr, "Run Result completed heading does not fit\n");
		return false;
	}
	assets->failed_heading = dw_create_text_tex(failed_text, C_WHITE);
	if (!rr_texture_fits_header(assets->failed_heading, g_failure_layout.box)) {
		fprintf(stderr, "Run Result failed heading does not fit\n");
		return false;
	}
	assets->inconclusive_heading =
		dw_create_text_tex(inconclusive_text, C_WHITE);
	if (!rr_texture_fits_header(assets->inconclusive_heading,
	                            g_failure_layout.box)) {
		fprintf(stderr, "Run Result inconclusive heading does not fit\n");
		return false;
	}

	const iface_btn_t *previous_back =
		previous != NULL ? previous->back_button : NULL;
	const iface_btn_t *previous_continue =
		previous != NULL ? previous->continue_button : NULL;
	const iface_btn_t *previous_inspect =
		previous != NULL ? previous->inspect_button : NULL;
	if (!rr_create_button(&assets->back_button, g_failure_layout.back_button,
	                      L10N_KEY_NAVIGATION_BACK, back_text,
	                      previous_back) ||
	    !rr_create_button(&assets->continue_button,
	                      g_success_layout.continue_button,
	                      L10N_KEY_NAVIGATION_CONTINUE, continue_text,
	                      previous_continue) ||
	    !rr_create_button(&assets->inspect_button,
	                      g_success_layout.continue_button,
	                      L10N_KEY_RESULT_ACTION_INSPECT, inspect_text,
	                      previous_inspect)) {
		return false;
	}
	return true;
}

static void rr_destroy_assets(rr_assets_t *assets)
{
	if (assets == NULL) {
		return;
	}
	if (assets->inspect_button != NULL) {
		bt_destroy_iface_btn(assets->inspect_button);
	}
	if (assets->continue_button != NULL) {
		bt_destroy_iface_btn(assets->continue_button);
	}
	if (assets->back_button != NULL) {
		bt_destroy_iface_btn(assets->back_button);
	}
	dw_free_texture(assets->completed_heading);
	dw_free_texture(assets->failed_heading);
	dw_free_texture(assets->inconclusive_heading);
	for (int operation_id = INPUT_BUFFER_EMPTY;
	     operation_id < OPERATION_MAX; operation_id++) {
		tx_free_styled_text(assets->messages[operation_id]);
	}
	*assets = (rr_assets_t){0};
}

static bool rr_refresh_if_stale(void)
{
	if (!g_initialized) {
		return false;
	}
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		fprintf(stderr, "Cannot refresh Run Result without initialized localization\n");
		return false;
	}
	if (revision == g_asset_revision) {
		return true;
	}
	if (revision == g_failed_revision) {
		return false;
	}

	rr_assets_t replacement = {0};
	if (!rr_build_assets(l10n_current_language(), &g_result_assets,
	                     &replacement)) {
		rr_destroy_assets(&replacement);
		g_failed_revision = revision;
		fprintf(stderr, "Run Result localization refresh failed at revision %llu\n",
		        (unsigned long long)revision);
		return false;
	}

	rr_assets_t previous = g_result_assets;
	g_result_assets = replacement;
	g_asset_revision = revision;
	g_failed_revision = 0;
	rr_destroy_assets(&previous);
	return true;
}

bool rr_initialize(void)
{
	if (g_initialized) {
		return rr_refresh_if_stale();
	}
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		fprintf(stderr, "Cannot initialize Run Result before localization\n");
		return false;
	}
	if (!rr_resolve_layout()) {
		rr_destroy();
		return false;
	}

	rr_assets_t assets = {0};
	if (!rr_build_assets(l10n_current_language(), NULL, &assets)) {
		rr_destroy_assets(&assets);
		rr_destroy();
		return false;
	}
	g_result_assets = assets;
	g_asset_revision = revision;
	g_failed_revision = 0;
	g_initialized = true;
	rr_reset_state();
	return true;
}

void rr_destroy(void)
{
	rr_destroy_assets(&g_result_assets);
	g_initialized = false;
	g_asset_revision = 0;
	g_failed_revision = 0;
	g_layout_resolved = false;
	g_failure_layout = (run_result_layout_t){0};
	g_success_layout = (run_result_layout_t){0};
	rr_reset_state();
}

run_result_action_t rr_update(int operation_id)
{
	if (operation_id == NO_OPERATION) {
		rr_reset_state();
		return RUN_RESULT_ACTION_NONE;
	}
	if (!rr_is_valid_operation(operation_id)) {
		fprintf(stderr, "Run Result received invalid operation ID: %d\n",
		        operation_id);
		return RUN_RESULT_ACTION_NONE;
	}
	if (!g_initialized || em_get_escape_state()) {
		return RUN_RESULT_ACTION_NONE;
	}

	if (operation_id != g_presented_operation_id) {
		g_presented_operation_id = operation_id;
		g_result_sound_played = false;
		g_failed_revision = 0;
	}
	(void)rr_refresh_if_stale();

	run_result_layout_t layout;
	if (!rr_get_layout(rr_has_second_button(operation_id), &layout) ||
	    !rr_assign_button_rectangles(&layout)) {
		return RUN_RESULT_ACTION_NONE;
	}
	if (!g_result_sound_played) {
		Mix_Chunk *sound = rr_is_success(operation_id) ?
			g_sfx_run_win : g_sfx_run_error;
		if (sound != NULL) {
			Mix_PlayChannel(-1, sound, 0);
		}
		g_result_sound_played = true;
	}

	if (bt_chk_rel_iface_btn(g_result_assets.back_button,
	                         g_sfx_iface_back_cancel)) {
		ms_consume_left_release();
		return RUN_RESULT_ACTION_BACK;
	}
	if (rr_is_success(operation_id) &&
	    bt_chk_rel_iface_btn(g_result_assets.continue_button, g_sfx_select)) {
		ms_consume_left_release();
		return RUN_RESULT_ACTION_CONTINUE;
	}
	if (rr_is_inspectable(operation_id) &&
	    bt_chk_rel_iface_btn(g_result_assets.inspect_button, g_sfx_select)) {
		ms_consume_left_release();
		return RUN_RESULT_ACTION_INSPECT;
	}
	return RUN_RESULT_ACTION_NONE;
}

void rr_render(int operation_id)
{
	if (operation_id == NO_OPERATION || !g_initialized) {
		return;
	}
	if (!rr_is_valid_operation(operation_id)) {
		fprintf(stderr, "Run Result cannot render invalid operation ID: %d\n",
		        operation_id);
		return;
	}
	(void)rr_refresh_if_stale();
	if (em_get_escape_state()) {
		return;
	}

	run_result_layout_t layout;
	if (!rr_get_layout(rr_has_second_button(operation_id), &layout) ||
	    !rr_assign_button_rectangles(&layout)) {
		return;
	}
	tx_styled_text_t *message = rr_get_message(operation_id);
	texture_t *header = g_result_assets.failed_heading;
	if (rr_is_success(operation_id)) {
		header = g_result_assets.completed_heading;
	} else if (rr_is_inconclusive(operation_id)) {
		header = g_result_assets.inconclusive_heading;
	}
	if (message == NULL || header == NULL) {
		fprintf(stderr, "Run Result resources unavailable for operation ID: %d\n",
		        operation_id);
		return;
	}

	if (rr_is_inconclusive(operation_id)) {
		dw_draw_iface_box(layout.box, header);
	} else {
		dw_draw_iface_box_with_status(layout.box, header,
		                              rr_is_success(operation_id));
	}
	tx_draw_styled_text(layout.message, layout.text_height, message, 0);
	bt_draw_iface_btn(g_result_assets.back_button, false, g_sfx_iface_hover);
	if (rr_is_success(operation_id)) {
		bt_draw_iface_btn(g_result_assets.continue_button, false,
		                  g_sfx_iface_hover);
	} else if (rr_is_inspectable(operation_id)) {
		bt_draw_iface_btn(g_result_assets.inspect_button, false,
		                  g_sfx_iface_hover);
	}
}
