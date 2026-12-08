#include "ui/tutorial_review_trv.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw_dw.h"
#include "localization_l10n.h"
#include "media/audio_au.h"
#include "mouse_ms.h"
#include "text_tx.h"
#include "tutorial_tr.h"
#include "ui/button_bt.h"
#include "ui/typography_ty.h"

enum {
	TRV_FOOTER_GAP = 12,
	TRV_BODY_FOOTER_GAP = 20
};

typedef struct trv_entry_t {
	tx_styled_text_t *body;
	texture_t *header;
	int page_count;
} trv_entry_t;

typedef struct trv_assets_t {
	trv_entry_t *entries;
	int entry_count;
	int rows_per_page;
	int total_pages;
	int page_index;
	SDL_Rect frame;
	SDL_Rect body;
	SDL_Rect previous_rect;
	SDL_Rect next_rect;
	SDL_Rect close_rect;
	SDL_Rect counter_rect;
	iface_btn_t *previous;
	iface_btn_t *next;
	iface_btn_t *close;
	texture_t *counter;
	uint64_t revision;
} trv_assets_t;

struct trv_controller_t {
	trv_assets_t assets;
	int page_index;
	uint64_t failed_revision;
	bool active;
	bool frame_owned;
};

static void trv_destroy_assets(trv_assets_t *assets)
{
	if (assets == NULL) return;
	if (assets->entries != NULL) {
		for (int index = 0; index < assets->entry_count; index++) {
			tx_free_styled_text(assets->entries[index].body);
			dw_free_texture(assets->entries[index].header);
		}
	}
	free(assets->entries);
	if (assets->previous != NULL) bt_destroy_iface_btn(assets->previous);
	if (assets->next != NULL) bt_destroy_iface_btn(assets->next);
	if (assets->close != NULL) bt_destroy_iface_btn(assets->close);
	dw_free_texture(assets->counter);
	memset(assets, 0, sizeof(*assets));
}

static bool trv_lookup(l10n_language_t language, l10n_key_t key,
	                   const char **text)
{
	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	if ((result.status != L10N_OK && result.status != L10N_FALLBACK) ||
	    result.text == NULL || result.text[0] == '\0') {
		fprintf(stderr, "Tutorial Review: localization key '%s' is unavailable\n",
		        l10n_key_name(key) != NULL ? l10n_key_name(key) : "<invalid>");
		return false;
	}
	*text = result.text;
	return true;
}

static bool trv_create_button(iface_btn_t **button, SDL_Rect rect,
	                          const char *label, bool enabled)
{
	texture_t *texture = dw_create_text_tex(label, C_WHITE);
	if (texture == NULL || texture->w <= 0 || texture->h <= 0) {
		dw_free_texture(texture);
		fprintf(stderr, "Tutorial Review: button label texture creation failed\n");
		return false;
	}
	iface_btn_t *replacement = bt_create_iface_btn(rect, texture, enabled);
	if (replacement == NULL) {
		dw_free_texture(texture);
		fprintf(stderr, "Tutorial Review: button allocation failed\n");
		return false;
	}
	*button = replacement;
	return true;
}

static bool trv_locate_page(const trv_assets_t *assets, int page,
	                        int *entry_index, int *subpage)
{
	if (assets == NULL || entry_index == NULL || subpage == NULL ||
	    page < 0 || page >= assets->total_pages) {
		return false;
	}
	int remaining = page;
	for (int index = 0; index < assets->entry_count; index++) {
		if (remaining < assets->entries[index].page_count) {
			*entry_index = index;
			*subpage = remaining;
			return true;
		}
		remaining -= assets->entries[index].page_count;
	}
	return false;
}

static bool trv_create_counter(
	const trv_assets_t *assets, int page, texture_t **counter)
{
	if (assets == NULL || counter == NULL || assets->total_pages <= 0 ||
	    page < 0 || page >= assets->total_pages) {
		return false;
	}
	char text[48];
	int written = snprintf(text, sizeof(text), "%d / %d",
	                       page + 1, assets->total_pages);
	if (written < 0 || (size_t)written >= sizeof(text)) {
		fprintf(stderr, "Tutorial Review: page counter formatting failed\n");
		return false;
	}
	texture_t *replacement = dw_create_text_tex(text, C_WHITE);
	if (replacement == NULL || replacement->w <= 0 || replacement->h <= 0) {
		dw_free_texture(replacement);
		fprintf(stderr, "Tutorial Review: page counter creation failed\n");
		return false;
	}
	*counter = replacement;
	return true;
}

static bool trv_set_page(trv_assets_t *assets, int page)
{
	if (assets == NULL || page < 0 || page >= assets->total_pages) {
		return false;
	}
	if (assets->counter != NULL && assets->page_index == page) {
		assets->previous->enabled = page > 0;
		assets->next->enabled = page + 1 < assets->total_pages;
		return true;
	}
	texture_t *replacement = NULL;
	if (!trv_create_counter(assets, page, &replacement)) return false;
	dw_free_texture(assets->counter);
	assets->counter = replacement;
	assets->page_index = page;
	assets->previous->enabled = page > 0;
	assets->next->enabled = page + 1 < assets->total_pages;
	return true;
}

static bool trv_build_assets(
	l10n_language_t language, int requested_entry, int requested_subpage,
	trv_assets_t *assets, int *page_index)
{
	if (assets == NULL || page_index == NULL ||
	    l10n_language_code(language) == NULL) {
		fprintf(stderr, "Tutorial Review: invalid language or output state\n");
		return false;
	}
	int step_count = tr_get_step_count();
	if (step_count <= 0) {
		fprintf(stderr, "Tutorial Review: no tutorial steps are available\n");
		return false;
	}
	int reviewable_count = 0;
	for (int index = 0; index < step_count; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		if (step != NULL && step->reviewable) reviewable_count++;
	}
	if (reviewable_count <= 0 ||
	    (size_t)reviewable_count > SIZE_MAX / sizeof(*assets->entries)) {
		fprintf(stderr, "Tutorial Review: no reviewable explanations are available\n");
		return false;
	}

	const tx_text_box_options_t box_options = {
		.position = TX_CENTER_BOX,
		.large_box = true
	};
	SDL_Rect tutorial_box, tutorial_content;
	int text_height = 0;
	if (!tx_get_text_box_rects(
	        &box_options, &tutorial_box, &tutorial_content, &text_height)) {
		fprintf(stderr, "Tutorial Review: tutorial body geometry is invalid\n");
		return false;
	}
	SDL_Rect button_size = bt_get_modal_button_size();
	if (button_size.w <= 0 || button_size.h <= 0 ||
	    tutorial_content.h / text_height <= 0) {
		fprintf(stderr, "Tutorial Review: modal content geometry is invalid\n");
		return false;
	}
	int footer_width = 3 * button_size.w + 2 * TRV_FOOTER_GAP;
	int frame_width = tutorial_box.w;
	if (footer_width > tutorial_content.w) {
		frame_width += footer_width - tutorial_content.w;
	}
	int footer_height = TRV_BODY_FOOTER_GAP + text_height +
	                    TRV_FOOTER_GAP + button_size.h;
	int frame_height = 0;
	if (!dw_get_iface_outer_height_for_content(
	        tutorial_content.h + footer_height, &frame_height)) {
		fprintf(stderr, "Tutorial Review: footer geometry is invalid\n");
		return false;
	}
	if (!dw_get_iface_centered_box(
	        frame_width, frame_height, &assets->frame)) {
		fprintf(stderr, "Tutorial Review: centered frame geometry is invalid\n");
		return false;
	}
	SDL_Rect content = dw_get_iface_content_box(assets->frame);
	if (content.w <= 0 || content.h <= 0 || button_size.w <= 0 ||
	    button_size.h <= 0 || text_height <= 0 ||
	    content.w < footer_width) {
		fprintf(stderr, "Tutorial Review: modal content geometry is invalid\n");
		return false;
	}
	int buttons_y = content.y + content.h - button_size.h;
	int counter_y = buttons_y - text_height - TRV_FOOTER_GAP;
	int body_height = counter_y - content.y - TRV_BODY_FOOTER_GAP;
	if (body_height <= 0 || body_height / text_height <= 0) {
		fprintf(stderr, "Tutorial Review: no body rows fit above the footer\n");
		return false;
	}
	assets->body = (SDL_Rect){
		.x = content.x + (content.w - tutorial_content.w) / 2,
		.y = content.y,
		.w = tutorial_content.w, .h = body_height
	};
	assets->rows_per_page = body_height / text_height;
	assets->previous_rect = (SDL_Rect){
		.x = content.x, .y = buttons_y,
		.w = button_size.w, .h = button_size.h
	};
	assets->close_rect = (SDL_Rect){
		.x = content.x + (content.w - button_size.w) / 2,
		.y = buttons_y, .w = button_size.w, .h = button_size.h
	};
	assets->next_rect = (SDL_Rect){
		.x = content.x + content.w - button_size.w,
		.y = buttons_y, .w = button_size.w, .h = button_size.h
	};
	assets->counter_rect = (SDL_Rect){
		.x = content.x, .y = counter_y,
		.w = content.w, .h = text_height
	};
	assets->entries = calloc((size_t)reviewable_count, sizeof(*assets->entries));
	if (assets->entries == NULL) {
		fprintf(stderr, "Tutorial Review: explanation allocation failed\n");
		return false;
	}

	const char *previous_label = NULL;
	const char *next_label = NULL;
	const char *close_label = NULL;
	if (!trv_lookup(language, L10N_KEY_TUTORIAL_REVIEW_PREVIOUS,
	                &previous_label) ||
	    !trv_lookup(language, L10N_KEY_TUTORIAL_REVIEW_NEXT, &next_label) ||
	    !trv_lookup(language, L10N_KEY_TUTORIAL_REVIEW_CLOSE, &close_label)) {
		return false;
	}

	const tx_styled_text_options_t options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = true,
		.exclude_directive_lines = true,
		.body_color = C_WHITE
	};
	int target_entry = requested_entry;
	int target_subpage = requested_subpage;
	bool target_found = false;
	for (int index = 0; index < step_count; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		if (step == NULL || !step->reviewable) continue;
		const char *source = tr_get_step_source_text(step, language);
		tx_styled_text_t *body = tx_create_styled_text_for_width(
			assets->body.w, text_height, source, &options);
		if (body == NULL || body->row_count <= 0) {
			tx_free_styled_text(body);
			fprintf(stderr,
			        "Tutorial Review: flagged explanation could not be rendered\n");
			return false;
		}
		if (body->row_count > INT_MAX - assets->rows_per_page + 1) {
			tx_free_styled_text(body);
			fprintf(stderr, "Tutorial Review: explanation page count overflow\n");
			return false;
		}
		int page_count =
			(body->row_count + assets->rows_per_page - 1) /
			assets->rows_per_page;
		texture_t *header = NULL;
		if (step->header != TUTORIAL_HEADER_NONE) {
			header = tx_create_header_texture_for_language(
				(int)step->header, language);
			if (header == NULL) {
				tx_free_styled_text(body);
				fprintf(stderr,
				        "Tutorial Review: explanation header creation failed\n");
				return false;
			}
		}
		if (page_count <= 0 || page_count > INT_MAX - assets->total_pages) {
			tx_free_styled_text(body);
			dw_free_texture(header);
			fprintf(stderr, "Tutorial Review: total page count overflow\n");
			return false;
		}
		assets->entries[assets->entry_count] = (trv_entry_t){
			.body = body, .header = header, .page_count = page_count
		};
		if (assets->entry_count == target_entry) {
			target_found = true;
			if (target_subpage >= page_count) target_subpage = page_count - 1;
		}
		assets->entry_count++;
		assets->total_pages += page_count;
	}
	if (assets->entry_count != reviewable_count || assets->total_pages <= 0) {
		fprintf(stderr, "Tutorial Review: explanation enumeration was incomplete\n");
		return false;
	}
	if (!target_found) {
		target_entry = 0;
		target_subpage = 0;
	}
	int page = target_subpage;
	for (int index = 0; index < target_entry; index++) {
		if (page > INT_MAX - assets->entries[index].page_count) {
			fprintf(stderr, "Tutorial Review: selected page index overflow\n");
			return false;
		}
		page += assets->entries[index].page_count;
	}
	if (page < 0 || page >= assets->total_pages) {
		fprintf(stderr, "Tutorial Review: selected page is outside the review\n");
		return false;
	}
	if (!trv_create_button(&assets->previous, assets->previous_rect,
	                       previous_label, page > 0) ||
	    !trv_create_button(&assets->next, assets->next_rect,
	                       next_label, page + 1 < assets->total_pages) ||
	    !trv_create_button(&assets->close, assets->close_rect,
	                       close_label, true) ||
	    !trv_create_counter(assets, page, &assets->counter)) {
		return false;
	}
	assets->page_index = page;
	assets->revision = l10n_revision();
	*page_index = page;
	return true;
}

static bool trv_refresh(trv_controller_t *controller, bool retry)
{
	if (controller == NULL) return false;
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		fprintf(stderr, "Tutorial Review: localization is not initialized\n");
		return false;
	}
	if (controller->assets.revision == revision) return true;
	if (!retry && controller->failed_revision == revision) return false;
	int entry = 0;
	int subpage = 0;
	if (controller->assets.entry_count > 0 &&
	    !trv_locate_page(&controller->assets, controller->page_index,
	                     &entry, &subpage)) {
		fprintf(stderr, "Tutorial Review: current page state is invalid\n");
		return false;
	}
	controller->failed_revision = revision;
	trv_assets_t replacement = {0};
	int replacement_page = 0;
	if (!trv_build_assets(l10n_current_language(), entry, subpage,
	                      &replacement, &replacement_page)) {
		trv_destroy_assets(&replacement);
		fprintf(stderr,
		        "Tutorial Review: localized presentation refresh failed\n");
		return false;
	}
	trv_assets_t previous = controller->assets;
	controller->assets = replacement;
	controller->page_index = replacement_page;
	controller->failed_revision = 0;
	trv_destroy_assets(&previous);
	return true;
}

trv_controller_t *trv_create(void)
{
	trv_controller_t *controller = calloc(1, sizeof(*controller));
	if (controller == NULL) {
		fprintf(stderr, "Tutorial Review: controller allocation failed\n");
		return NULL;
	}
	return controller;
}

static void trv_close(trv_controller_t *controller)
{
	if (controller == NULL || !controller->active) return;
	controller->active = false;
	controller->frame_owned = true;
	ms_consume_pointer_input(true);
}

void trv_clear(trv_controller_t *controller)
{
	if (controller == NULL) return;
	trv_close(controller);
	trv_destroy_assets(&controller->assets);
	controller->page_index = 0;
	controller->failed_revision = 0;
	controller->frame_owned = false;
	tr_set_review_suspended(false);
}

void trv_destroy(trv_controller_t **controller)
{
	if (controller == NULL || *controller == NULL) return;
	trv_clear(*controller);
	free(*controller);
	*controller = NULL;
}

bool trv_open(trv_controller_t *controller)
{
	if (controller == NULL || controller->active ||
	    !tr_are_tutorials_enabled() ||
	    tr_get_reviewable_step_count() <= 0) {
		return false;
	}
	if (controller->assets.entry_count <= 0 ||
	    controller->assets.revision != l10n_revision()) {
		if (!trv_refresh(controller, true)) return false;
	}
	if (!trv_set_page(&controller->assets, 0)) return false;
	controller->page_index = 0;
	controller->active = true;
	controller->frame_owned = true;
	tr_set_review_suspended(true);
	ms_consume_pointer_input(true);
	return true;
}

bool trv_update(trv_controller_t *controller)
{
	if (controller == NULL) return false;
	if (controller->active && !tr_are_tutorials_enabled()) {
		trv_close(controller);
	}
	if (!controller->active) return controller->frame_owned;
	(void)trv_refresh(controller, false);
	controller->frame_owned = true;
	bool close = bt_chk_rel_iface_btn(
		controller->assets.close, g_sfx_iface_back_cancel);
	bool previous = !close && bt_chk_rel_iface_btn(
		controller->assets.previous, g_sfx_iface_back_cancel);
	bool next = !close && !previous && bt_chk_rel_iface_btn(
		controller->assets.next, g_sfx_iface_back_cancel);
	if (close) {
		controller->active = false;
	} else if (previous && controller->page_index > 0) {
		int page = controller->page_index - 1;
		if (trv_set_page(&controller->assets, page)) {
			controller->page_index = page;
		}
	} else if (next &&
	           controller->page_index + 1 < controller->assets.total_pages) {
		int page = controller->page_index + 1;
		if (trv_set_page(&controller->assets, page)) {
			controller->page_index = page;
		}
	}
	ms_consume_pointer_input(close);
	return true;
}

bool trv_handle_escape(trv_controller_t *controller)
{
	if (controller == NULL || !controller->active) return false;
	trv_close(controller);
	return true;
}

bool trv_is_active(const trv_controller_t *controller)
{
	return controller != NULL && controller->active;
}

bool trv_owns_frame(const trv_controller_t *controller)
{
	return controller != NULL && controller->frame_owned;
}

void trv_draw(const trv_controller_t *controller)
{
	if (controller == NULL || !controller->active ||
	    controller->assets.entry_count <= 0) {
		return;
	}
	int entry_index = 0;
	int subpage = 0;
	if (!trv_locate_page(&controller->assets, controller->page_index,
	                     &entry_index, &subpage)) {
		fprintf(stderr, "Tutorial Review: current page could not be resolved\n");
		return;
	}
	const trv_entry_t *entry = &controller->assets.entries[entry_index];
	dw_draw_iface_box(controller->assets.frame, entry->header);
	tx_draw_styled_text_page(
		controller->assets.body, ty_message_height(), entry->body,
		subpage * controller->assets.rows_per_page);
	dw_draw_texture_fit_h(
		controller->assets.counter_rect, controller->assets.counter);
	(void)bt_draw_iface_btn(
		controller->assets.previous, false, g_sfx_iface_hover);
	(void)bt_draw_iface_btn(
		controller->assets.next, false, g_sfx_iface_hover);
	(void)bt_draw_iface_btn(
		controller->assets.close, false, g_sfx_iface_hover);
}

void trv_finish_frame(trv_controller_t *controller)
{
	if (controller == NULL) return;
	controller->frame_owned = false;
	if (!controller->active && tr_is_review_suspended()) {
		tr_set_review_suspended(false);
	}
}

#ifdef TRV_TESTING
bool trv_get_state_for_testing(
	const trv_controller_t *controller, int *page_index, int *total_pages,
	SDL_Rect *frame, SDL_Rect *body, SDL_Rect *previous, SDL_Rect *next,
	SDL_Rect *close, const tx_styled_text_t **current_body)
{
	if (controller == NULL || controller->assets.entry_count <= 0) return false;
	int entry_index = 0;
	int subpage = 0;
	if (!trv_locate_page(&controller->assets, controller->page_index,
	                     &entry_index, &subpage)) {
		return false;
	}
	(void)subpage;
	if (page_index != NULL) *page_index = controller->page_index;
	if (total_pages != NULL) *total_pages = controller->assets.total_pages;
	if (frame != NULL) *frame = controller->assets.frame;
	if (body != NULL) *body = controller->assets.body;
	if (previous != NULL) *previous = controller->assets.previous_rect;
	if (next != NULL) *next = controller->assets.next_rect;
	if (close != NULL) *close = controller->assets.close_rect;
	if (current_body != NULL) {
		*current_body = controller->assets.entries[entry_index].body;
	}
	return true;
}
#endif
