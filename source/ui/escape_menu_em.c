#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <SDL.h>
#include <SDL_mixer.h>
#include "media/audio_au.h"
#include "ui/escape_menu_em.h"
#include "ui/button_bt.h"
#include "aux.h"
#include "draw_dw.h"
#include "sdl_config.h"
#include "localization_l10n.h"
#include "storage/preferences_pf.h"

enum {
	ESC_MENU_BOX_W = 420,
	ESC_MENU_BUTTON_W = 364,
	ESC_MENU_BUTTON_H = 60,
	ESC_MENU_BUTTON_SPACE = 12,
	ESC_MENU_CONTENT_MARGIN = 18,
	ESC_MENU_MAX_BUTTONS = 4,
	ESC_MENU_MAIN_BUTTONS = 4,
	ESC_MENU_LANGUAGE_BUTTONS = 3
};

typedef struct em_assets_t {
	texture_t *header;
	iface_btn_t *buttons[ESC_MENU_MAX_BUTTONS];
} em_assets_t;

typedef struct em_state_t {
	em_assets_t assets;
	EscapeMenuView view;
	const char *language_preference_path;
	bool visible;
	bool initialized;
} em_state_t;

static em_state_t g_escape_menu_state;

static size_t em_button_count(EscapeMenuView view)
{
	switch (view) {
	case ESC_MENU_VIEW_MAIN:
		return ESC_MENU_MAIN_BUTTONS;
	case ESC_MENU_VIEW_LANGUAGE:
		return ESC_MENU_LANGUAGE_BUTTONS;
	default:
		return 0;
	}
}

static int em_button_group_height(EscapeMenuView view)
{
	size_t count = em_button_count(view);
	if (count == 0) {
		return 0;
	}
	return (int)count * ESC_MENU_BUTTON_H +
	       ((int)count - 1) * ESC_MENU_BUTTON_SPACE;
}

SDL_Rect em_get_menu_rect(void)
{
	/* Keep 18 logical pixels above and below the main-view group. */
	int content_height = em_button_group_height(ESC_MENU_VIEW_MAIN) +
	                     2 * ESC_MENU_CONTENT_MARGIN;
	int outer_height = 0;
	if (!dw_get_iface_outer_height_for_content(content_height, &outer_height)) {
		SDL_Log("Could not calculate escape menu frame height");
		return (SDL_Rect){0};
	}

	SDL_Rect rect = {0};
	if (!dw_get_iface_centered_box(ESC_MENU_BOX_W, outer_height, &rect)) {
		SDL_Log("Escape menu frame does not fit on the logical canvas");
		return (SDL_Rect){0};
	}
	return rect;
}

static SDL_Rect em_button_rect(EscapeMenuView view, size_t index)
{
	size_t count = em_button_count(view);
	if (count == 0 || index >= count) {
		return (SDL_Rect){0};
	}

	SDL_Rect menu_box = em_get_menu_rect();
	if (menu_box.w <= 0 || menu_box.h <= 0) {
		return (SDL_Rect){0};
	}
	SDL_Rect content = dw_get_iface_content_box(menu_box);
	int group_height = em_button_group_height(view);
	SDL_Rect rect = {
		.x = content.x + (content.w - ESC_MENU_BUTTON_W) / 2,
		.y = content.y + (content.h - group_height) / 2 +
		     (int)index * (ESC_MENU_BUTTON_H + ESC_MENU_BUTTON_SPACE),
		.w = ESC_MENU_BUTTON_W,
		.h = ESC_MENU_BUTTON_H
	};
	return rect;
}

static bool em_lookup_text(l10n_language_t language, l10n_key_t key,
	                       const char **text)
{
	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	if ((result.status != L10N_OK && result.status != L10N_FALLBACK) ||
	    result.text == NULL || result.text[0] == '\0') {
		SDL_Log("Could not resolve escape menu localization key '%s'",
		        l10n_key_name(key) != NULL ? l10n_key_name(key) : "<invalid>");
		return false;
	}
	*text = result.text;
	return true;
}

static l10n_key_t em_heading_key(EscapeMenuView view)
{
	switch (view) {
	case ESC_MENU_VIEW_MAIN:
		return L10N_KEY_MENU_ESCAPE_HEADING;
	case ESC_MENU_VIEW_LANGUAGE:
		return L10N_KEY_MENU_LANGUAGE_HEADING;
	default:
		return L10N_KEY_COUNT;
	}
}

static l10n_key_t em_button_key(EscapeMenuView view, size_t index)
{
	if (view == ESC_MENU_VIEW_MAIN) {
		switch (index) {
		case 0:
			return L10N_KEY_MENU_ESCAPE_RESUME;
		case 1:
			return sdl_is_fullscreen() ?
				L10N_KEY_MENU_ESCAPE_WINDOWED : L10N_KEY_MENU_ESCAPE_FULLSCREEN;
		case 2:
			return L10N_KEY_MENU_ESCAPE_LANGUAGE;
		case 3:
			return L10N_KEY_MENU_ESCAPE_QUIT;
		default:
			return L10N_KEY_COUNT;
		}
	}
	if (view == ESC_MENU_VIEW_LANGUAGE) {
		switch (index) {
		case 0:
			return L10N_KEY_LANGUAGE_ENGLISH;
		case 1:
			return L10N_KEY_LANGUAGE_SPANISH;
		case 2:
			return L10N_KEY_NAVIGATION_BACK;
		default:
			return L10N_KEY_COUNT;
		}
	}
	return L10N_KEY_COUNT;
}

static bool em_create_button(iface_btn_t **button, SDL_Rect rect,
	                         l10n_key_t key, const char *text, bool enabled,
	                         const iface_btn_t *previous)
{
	texture_t *texture = dw_create_text_tex(text, C_WHITE);
	if (texture == NULL) {
		SDL_Log("Could not create escape menu text texture for key '%s'",
		        l10n_key_name(key));
		return false;
	}

	iface_btn_t *replacement = bt_create_iface_btn(rect, texture, enabled);
	if (replacement == NULL) {
		dw_free_texture(texture);
		SDL_Log("Could not create escape menu button for key '%s'",
		        l10n_key_name(key));
		return false;
	}
	if (previous != NULL) {
		replacement->hovered = previous->hovered;
	}
	*button = replacement;
	return true;
}

static void em_destroy_assets(em_assets_t *assets)
{
	for (size_t index = ESC_MENU_MAX_BUTTONS; index > 0; index--) {
		if (assets->buttons[index - 1] != NULL) {
			bt_destroy_iface_btn(assets->buttons[index - 1]);
		}
	}
	dw_free_texture(assets->header);
	memset(assets, 0, sizeof(*assets));
}

static bool em_build_assets(EscapeMenuView view, l10n_language_t language,
	                        em_assets_t *assets)
{
	size_t count = em_button_count(view);
	l10n_key_t heading_key = em_heading_key(view);
	const char *heading = NULL;
	if (count == 0 || heading_key == L10N_KEY_COUNT ||
	    !em_lookup_text(language, heading_key, &heading)) {
		return false;
	}

	assets->header = dw_create_text_tex(heading, C_GREY);
	if (assets->header == NULL) {
		SDL_Log("Could not create escape menu heading texture");
		return false;
	}

	for (size_t index = 0; index < count; index++) {
		l10n_key_t key = em_button_key(view, index);
		const char *text = NULL;
		if (key == L10N_KEY_COUNT ||
		    !em_lookup_text(language, key, &text)) {
			return false;
		}

		const iface_btn_t *previous = NULL;
		if (g_escape_menu_state.initialized &&
		    g_escape_menu_state.view == view) {
			previous = g_escape_menu_state.assets.buttons[index];
		}
		bool enabled = previous != NULL ? previous->enabled : true;
		if (view == ESC_MENU_VIEW_LANGUAGE && index < 2) {
			enabled = (index == 0 && language != L10N_ENGLISH) ||
			          (index == 1 && language != L10N_SPANISH);
		}
		SDL_Rect rect = previous != NULL ? previous->r :
			em_button_rect(view, index);
		if (!em_create_button(&assets->buttons[index], rect, key, text,
		                      enabled, previous)) {
			return false;
		}
	}
	return true;
}

static void em_commit_assets(EscapeMenuView view, em_assets_t *assets)
{
	em_assets_t previous = g_escape_menu_state.assets;
	g_escape_menu_state.assets = *assets;
	g_escape_menu_state.view = view;
	g_escape_menu_state.initialized = true;
	memset(assets, 0, sizeof(*assets));
	em_destroy_assets(&previous);
}

static bool em_change_view(EscapeMenuView view)
{
	if (!g_escape_menu_state.initialized ||
	    em_button_count(view) == 0) {
		return false;
	}
	if (g_escape_menu_state.view == view) {
		return true;
	}

	em_assets_t assets = {0};
	if (!em_build_assets(view, l10n_current_language(), &assets)) {
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(view, &assets);
	return true;
}

static bool em_apply_language(l10n_language_t language)
{
	if (l10n_language_code(language) == NULL ||
	    !g_escape_menu_state.initialized ||
	    g_escape_menu_state.view != ESC_MENU_VIEW_LANGUAGE) {
		SDL_Log("Invalid escape menu language selection");
		return false;
	}

	l10n_result_t availability =
		l10n_lookup_key_for_language(language, L10N_KEY_LANGUAGE_ENGLISH);
	if ((availability.status != L10N_OK &&
	     availability.status != L10N_FALLBACK) ||
	    availability.text == NULL) {
		SDL_Log("Localization is unavailable for escape menu language selection");
		return false;
	}

	l10n_language_t previous_language = l10n_current_language();
	if (l10n_language_code(previous_language) == NULL) {
		SDL_Log("Could not determine current escape menu language");
		return false;
	}
	if (language == previous_language) {
		return true;
	}

	em_assets_t assets = {0};
	if (!em_build_assets(ESC_MENU_VIEW_LANGUAGE, language, &assets)) {
		em_destroy_assets(&assets);
		return false;
	}

	l10n_status_t status = l10n_set_language(language);
	if (status != L10N_OK) {
		SDL_Log("Could not select escape menu language '%s'",
		        l10n_language_code(language));
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(ESC_MENU_VIEW_LANGUAGE, &assets);
	const char *preference_path = g_escape_menu_state.language_preference_path;
	char recovered_path[512];
	if (preference_path != NULL && *preference_path == '\0') {
		if (!ax_get_user_data_path(recovered_path, sizeof(recovered_path),
		                           PF_PREFERENCE_FILENAME)) {
			SDL_Log("Language changed to '%s', but the writable preference path could not be resolved",
			        l10n_language_code(language));
			return true;
		}
		preference_path = recovered_path;
	}
	pf_status_t preference_status = pf_save_language(preference_path, language);
	if (preference_status != PF_OK) {
		SDL_Log("Language changed to '%s', but its preference could not be saved (%s)",
		        l10n_language_code(language),
		        pf_status_name(preference_status));
	}
	return true;
}

SDL_Rect em_get_button_rect(EscapeMenuButton button)
{
	switch (button) {
	case EM_BUTTON_RESUME:
		return em_button_rect(ESC_MENU_VIEW_MAIN, 0);
	case EM_BUTTON_FULLSCREEN:
		return em_button_rect(ESC_MENU_VIEW_MAIN, 1);
	case EM_BUTTON_LANGUAGE:
		return em_button_rect(ESC_MENU_VIEW_MAIN, 2);
	case EM_BUTTON_EXIT:
		return em_button_rect(ESC_MENU_VIEW_MAIN, 3);
	case EM_BUTTON_LANGUAGE_ENGLISH:
		return em_button_rect(ESC_MENU_VIEW_LANGUAGE, 0);
	case EM_BUTTON_LANGUAGE_SPANISH:
		return em_button_rect(ESC_MENU_VIEW_LANGUAGE, 1);
	case EM_BUTTON_BACK:
		return em_button_rect(ESC_MENU_VIEW_LANGUAGE, 2);
	default:
		return (SDL_Rect){0};
	}
}

void em_toggle_escape_menu(void)
{
	if (!g_escape_menu_state.initialized) {
		SDL_Log("Cannot toggle escape menu before initialization");
		return;
	}
	if (g_escape_menu_state.visible &&
	    g_escape_menu_state.view == ESC_MENU_VIEW_LANGUAGE) {
		if (!em_change_view(ESC_MENU_VIEW_MAIN)) {
			SDL_Log("Could not return to the main escape menu");
			return;
		}
		if (g_sfx_iface_back_cancel) {
			Mix_PlayChannel(-1, g_sfx_iface_back_cancel, 0);
		}
		return;
	}

	g_escape_menu_state.visible = !g_escape_menu_state.visible;
	if (g_escape_menu_state.visible) {
		if (g_sfx_menu) Mix_PlayChannel(-1, g_sfx_menu, 0);
	} else if (g_sfx_iface_back_cancel) {
		Mix_PlayChannel(-1, g_sfx_iface_back_cancel, 0);
	}
}

bool em_get_escape_state(void)
{
	return g_escape_menu_state.visible;
}

bool em_handle_escape_key(void)
{
	if (!g_escape_menu_state.initialized) {
		return false;
	}
	em_toggle_escape_menu();
	return true;
}

EscapeMenuView em_get_menu_view(void)
{
	return g_escape_menu_state.view;
}

bool em_owns_frame_input(bool was_active, bool is_active)
{
	return was_active || is_active;
}

bool em_init_escape_menu(const char *language_preference_path)
{
	EscapeMenuView view = g_escape_menu_state.initialized ?
		g_escape_menu_state.view : ESC_MENU_VIEW_MAIN;
	em_assets_t assets = {0};
	if (!em_build_assets(view, l10n_current_language(), &assets)) {
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(view, &assets);
	g_escape_menu_state.language_preference_path = language_preference_path;
	return true;
}

bool em_refresh_escape_menu_text(void)
{
	if (!g_escape_menu_state.initialized) {
		return false;
	}

	em_assets_t assets = {0};
	if (!em_build_assets(g_escape_menu_state.view, l10n_current_language(),
	                     &assets)) {
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(g_escape_menu_state.view, &assets);
	return true;
}

void em_destroy_escape_menu(void)
{
	em_destroy_assets(&g_escape_menu_state.assets);
	memset(&g_escape_menu_state, 0, sizeof(g_escape_menu_state));
}

void em_render_escape_menu(bool show_menu)
{
	if (show_menu && g_escape_menu_state.initialized) {
		SDL_Rect rect = em_get_menu_rect();
		dw_draw_iface_box(rect, g_escape_menu_state.assets.header);
		size_t count = em_button_count(g_escape_menu_state.view);
		for (size_t index = 0; index < count; index++) {
			bt_draw_iface_btn(g_escape_menu_state.assets.buttons[index], false,
			                  g_sfx_iface_hover);
		}
	}
}

int em_update_escape_menu(bool show_menu)
{
	if (!show_menu || !g_escape_menu_state.initialized) {
		return ESC_MENU_NONE;
	}

	if (g_escape_menu_state.view == ESC_MENU_VIEW_MAIN) {
		if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[0], NULL)) {
			em_toggle_escape_menu();
		} else if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[1],
		                               g_sfx_select)) {
			bool was_fullscreen = sdl_is_fullscreen();
			int toggle_result = toggle_fullscreen();
			if ((toggle_result == 0 ||
			     sdl_is_fullscreen() != was_fullscreen) &&
			    !em_refresh_escape_menu_text()) {
				SDL_Log("Could not refresh escape menu text after display-mode change");
			}
		} else if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[2],
		                               g_sfx_select)) {
			if (!em_change_view(ESC_MENU_VIEW_LANGUAGE)) {
				SDL_Log("Could not open the escape menu language selector");
			}
		} else if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[3],
		                               g_sfx_select)) {
			return ESC_MENU_EXIT;
		}
		return ESC_MENU_NONE;
	}

	if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[0],
	                         g_sfx_select)) {
		(void)em_apply_language(L10N_ENGLISH);
	} else if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[1],
	                                g_sfx_select)) {
		(void)em_apply_language(L10N_SPANISH);
	} else if (bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[2],
	                                g_sfx_iface_back_cancel)) {
		if (!em_change_view(ESC_MENU_VIEW_MAIN)) {
			SDL_Log("Could not return to the main escape menu");
		}
	}
	return ESC_MENU_NONE;
}
