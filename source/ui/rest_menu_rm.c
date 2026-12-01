#include "ui/reset_menu_rm.h"

#include <stdint.h>
#include <string.h>

#include "draw_dw.h"
#include "localization_l10n.h"
#include "media/audio_au.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "ui/typography_ty.h"

enum {
	RST_MENU_BUTTON_W = 100,
	RST_MENU_BUTTON_H = 60,
	RST_MENU_BUTTON_INSET = 35
};

typedef struct rm_assets_t {
	texture_t *heading;
	texture_array_t *question;
	iface_btn_t *no_button;
	iface_btn_t *yes_button;
} rm_assets_t;

typedef struct rm_state_t {
	rm_assets_t assets;
	uint64_t asset_revision;
	uint64_t failed_revision;
	bool visible;
	bool initialized;
} rm_state_t;

static rm_state_t g_reset_menu;

static SDL_Rect rm_no_button_rect(void);
static SDL_Rect rm_yes_button_rect(void);

static void rm_destroy_assets(rm_assets_t *assets)
{
	if (assets == NULL) {
		return;
	}
	if (assets->yes_button != NULL) {
		bt_destroy_iface_btn(assets->yes_button);
	}
	if (assets->no_button != NULL) {
		bt_destroy_iface_btn(assets->no_button);
	}
	dw_free_texture_array(assets->question);
	dw_free_texture(assets->heading);
	memset(assets, 0, sizeof(*assets));
}

static bool rm_lookup_text(l10n_language_t language, l10n_key_t key,
	                       const char **text)
{
	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	if ((result.status != L10N_OK && result.status != L10N_FALLBACK) ||
	    result.text == NULL || result.text[0] == '\0') {
		SDL_Log("Could not resolve reset dialog localization key '%s'",
		        l10n_key_name(key) != NULL ? l10n_key_name(key) : "<invalid>");
		return false;
	}
	*text = result.text;
	return true;
}

static bool rm_create_button(iface_btn_t **button, SDL_Rect rect,
	                         l10n_key_t key, const char *text,
	                         const iface_btn_t *previous)
{
	texture_t *label = dw_create_text_tex(text, C_WHITE);
	if (label == NULL || label->w <= 0 || label->h <= 0) {
		dw_free_texture(label);
		SDL_Log("Could not create reset dialog button texture for key '%s'",
		        l10n_key_name(key));
		return false;
	}

	iface_btn_t *replacement = bt_create_iface_btn(
		rect, label, previous != NULL ? previous->enabled : true);
	if (replacement == NULL) {
		dw_free_texture(label);
		SDL_Log("Could not create reset dialog button for key '%s'",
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

static bool rm_build_assets(l10n_language_t language, rm_assets_t *assets)
{
	const char *heading_text = NULL;
	const char *question_text = NULL;
	const char *no_text = NULL;
	const char *yes_text = NULL;
	if (!rm_lookup_text(language, L10N_KEY_DIALOG_RESET_HEADING,
	                    &heading_text) ||
	    !rm_lookup_text(language, L10N_KEY_DIALOG_RESET_QUESTION,
	                    &question_text) ||
	    !rm_lookup_text(language, L10N_KEY_COMMON_NO, &no_text) ||
	    !rm_lookup_text(language, L10N_KEY_COMMON_YES, &yes_text)) {
		return false;
	}

	SDL_Rect dialog = dw_get_iface_big_center_box();
	SDL_Rect content = dw_get_iface_content_box(dialog);
	SDL_Rect no_rect = rm_no_button_rect();
	SDL_Rect yes_rect = rm_yes_button_rect();
	SDL_Rect header = dw_get_iface_header_box(dialog);
	int question_text_height = ty_message_height();
	if (dialog.w <= 0 || dialog.h <= 0 || content.w <= 0 ||
	    content.h <= RST_MENU_BUTTON_H || header.w <= 0 ||
	    question_text_height <= 0 || no_rect.w <= 0 || no_rect.h <= 0 ||
	    yes_rect.w <= 0 || yes_rect.h <= 0 ||
	    no_rect.x < content.x || yes_rect.x < no_rect.x + no_rect.w ||
	    yes_rect.x + yes_rect.w > content.x + content.w ||
	    no_rect.y != yes_rect.y || no_rect.y < content.y ||
	    no_rect.y + no_rect.h > content.y + content.h) {
		SDL_Log("Reset dialog geometry is invalid");
		return false;
	}

	assets->heading = dw_create_text_tex(heading_text, C_GREY);
	if (assets->heading == NULL || assets->heading->h <= 0) {
		SDL_Log("Could not create reset dialog heading texture");
		return false;
	}
	int64_t heading_width =
		(int64_t)assets->heading->w * dw_get_h_iface_header_txt() /
		assets->heading->h;
	if (heading_width <= 0 || heading_width > header.w) {
		SDL_Log("Reset dialog heading does not fit its header area");
		return false;
	}

	assets->question = dw_create_text_tex_array_by_h(
		content.w, question_text_height, C_WHITE, question_text);
	if (assets->question == NULL || assets->question->size <= 0 ||
	    assets->question->t == NULL) {
		SDL_Log("Could not create reset dialog question text");
		return false;
	}
	SDL_Rect question_box = content;
	question_box.h -= RST_MENU_BUTTON_H;
	int64_t wrapped_height =
		(int64_t)assets->question->size * question_text_height;
	int64_t wrapped_y =
		(int64_t)question_box.y + (question_box.h - wrapped_height) / 2;
	if (wrapped_height > question_box.h ||
	    wrapped_y + wrapped_height > no_rect.y) {
		SDL_Log("Reset dialog question does not fit its content area");
		return false;
	}
	for (int index = 0; index < assets->question->size; index++) {
		texture_t *line = assets->question->t[index];
		if (line == NULL) {
			continue;
		}
		if (line->w <= 0 || line->h <= 0 ||
		    (int64_t)line->w * question_text_height / line->h > content.w) {
			SDL_Log("Reset dialog question line exceeds its content width");
			return false;
		}
	}

	const iface_btn_t *previous_no = g_reset_menu.initialized ?
		g_reset_menu.assets.no_button : NULL;
	const iface_btn_t *previous_yes = g_reset_menu.initialized ?
		g_reset_menu.assets.yes_button : NULL;
	if (!rm_create_button(&assets->no_button, no_rect, L10N_KEY_COMMON_NO,
	                      no_text, previous_no) ||
	    !rm_create_button(&assets->yes_button, yes_rect, L10N_KEY_COMMON_YES,
	                      yes_text, previous_yes)) {
		return false;
	}
	return true;
}

static bool rm_refresh_if_stale(void)
{
	if (!g_reset_menu.initialized) {
		return false;
	}
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		SDL_Log("Cannot refresh reset dialog without initialized localization");
		return false;
	}
	if (revision == g_reset_menu.asset_revision) {
		return true;
	}
	if (revision == g_reset_menu.failed_revision) {
		return false;
	}

	rm_assets_t replacement = {0};
	if (!rm_build_assets(l10n_current_language(), &replacement)) {
		rm_destroy_assets(&replacement);
		g_reset_menu.failed_revision = revision;
		return false;
	}

	rm_assets_t previous = g_reset_menu.assets;
	g_reset_menu.assets = replacement;
	g_reset_menu.asset_revision = revision;
	g_reset_menu.failed_revision = 0;
	rm_destroy_assets(&previous);
	return true;
}

static SDL_Rect rm_no_button_rect(void)
{
	SDL_Rect dialog = dw_get_iface_big_center_box();
	SDL_Rect content = dw_get_iface_content_box(dialog);
	SDL_Rect rect = {
		.w = RST_MENU_BUTTON_W,
		.h = RST_MENU_BUTTON_H,
		.x = content.x + (content.w - 2 * RST_MENU_BUTTON_W) / 3,
		.y = dialog.y + dialog.h - RST_MENU_BUTTON_H - RST_MENU_BUTTON_INSET
	};
	return rect;
}

static SDL_Rect rm_yes_button_rect(void)
{
	SDL_Rect dialog = dw_get_iface_big_center_box();
	SDL_Rect content = dw_get_iface_content_box(dialog);
	SDL_Rect rect = {
		.w = RST_MENU_BUTTON_W,
		.h = RST_MENU_BUTTON_H,
		.x = content.x + RST_MENU_BUTTON_W +
		     2 * (content.w - 2 * RST_MENU_BUTTON_W) / 3,
		.y = dialog.y + dialog.h - RST_MENU_BUTTON_H - RST_MENU_BUTTON_INSET
	};
	return rect;
}

bool rm_chk_rst_menu_state(void)
{
	return g_reset_menu.visible;
}

bool rm_chk_rst_menu_btns(bool show_menu)
{
	bool reset = false;
	if (show_menu && g_reset_menu.initialized) {
		(void)rm_refresh_if_stale();
		if (bt_chk_rel_iface_btn(g_reset_menu.assets.no_button,
		                         g_sfx_iface_back_cancel)) {
			rm_set_rst_menu(false);
		} else if (bt_chk_rel_iface_btn(g_reset_menu.assets.yes_button,
		                                g_sfx_iface_back_cancel)) {
			reset = true;
			rm_set_rst_menu(false);
		}
	}
	return reset;
}

bool rm_init_rst_menu(void)
{
	if (g_reset_menu.initialized) {
		return rm_refresh_if_stale();
	}
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		SDL_Log("Cannot initialize reset dialog before localization");
		return false;
	}

	rm_assets_t assets = {0};
	if (!rm_build_assets(l10n_current_language(), &assets)) {
		rm_destroy_assets(&assets);
		return false;
	}
	g_reset_menu.assets = assets;
	g_reset_menu.asset_revision = revision;
	g_reset_menu.failed_revision = 0;
	g_reset_menu.initialized = true;
	return true;
}

void rm_destroy_rst_menu(void)
{
	rm_destroy_assets(&g_reset_menu.assets);
	memset(&g_reset_menu, 0, sizeof(g_reset_menu));
}

void rm_set_rst_menu(bool state)
{
	if (state && !g_reset_menu.initialized) {
		SDL_Log("Cannot show reset dialog before initialization");
		return;
	}
	bool was_visible = g_reset_menu.visible;
	g_reset_menu.visible = state;
	if (state) {
		if (!was_visible) {
			g_reset_menu.failed_revision = 0;
		}
		(void)rm_refresh_if_stale();
	} else {
		g_reset_menu.failed_revision = 0;
	}
}

void rm_render_rst_menu(bool show_menu)
{
	if (show_menu && g_reset_menu.initialized) {
		(void)rm_refresh_if_stale();
		SDL_Rect dialog = dw_get_iface_big_center_box();
		dw_draw_iface_box(dialog, g_reset_menu.assets.heading);

		SDL_Rect text_box = dw_get_iface_content_box(dialog);
		text_box.h -= RST_MENU_BUTTON_H;
		dw_draw_wrapped_texture_by_h(
			text_box, ty_message_height(), g_reset_menu.assets.question);

		bt_draw_iface_btn(g_reset_menu.assets.no_button,
		                  em_get_escape_state(), g_sfx_iface_hover);
		bt_draw_iface_btn(g_reset_menu.assets.yes_button,
		                  em_get_escape_state(), g_sfx_iface_hover);
	}
}
