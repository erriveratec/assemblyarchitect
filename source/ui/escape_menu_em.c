#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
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
#include "tutorial_tr.h"

enum {
	ESC_MENU_BOX_W = 448,
	ESC_MENU_BUTTON_W = 364,
	ESC_MENU_BUTTON_H = 60,
	ESC_MENU_BUTTON_SPACE = 12,
	ESC_MENU_CONTENT_MARGIN = 18,
	ESC_MENU_VISUAL_SAFE_MARGIN = 12,
	ESC_MENU_MAX_BUTTONS = 4
};

typedef struct em_assets_t {
	texture_t *header;
	iface_btn_t *buttons[ESC_MENU_MAX_BUTTONS];
} em_assets_t;

typedef struct em_state_t {
	em_assets_t assets;
	EscapeMenuView view;
	const char *preference_path;
	bool visible;
	bool initialized;
} em_state_t;

typedef struct em_view_descriptor_t {
	EscapeMenuView view;
	l10n_key_t heading_key;
	const EscapeMenuButton *buttons;
	size_t button_count;
} em_view_descriptor_t;

typedef struct em_snapshot_t {
	l10n_language_t language;
	bool fullscreen;
	bool tutorials_enabled;
} em_snapshot_t;

static const EscapeMenuButton em_main_buttons[] = {
	EM_BUTTON_RESUME, EM_BUTTON_FULLSCREEN, EM_BUTTON_SETTINGS, EM_BUTTON_EXIT
};
static const EscapeMenuButton em_settings_buttons[] = {
	EM_BUTTON_LANGUAGE, EM_BUTTON_TUTORIALS, EM_BUTTON_SETTINGS_BACK
};
static const EscapeMenuButton em_language_buttons[] = {
	EM_BUTTON_LANGUAGE_ENGLISH, EM_BUTTON_LANGUAGE_SPANISH, EM_BUTTON_BACK
};

static const em_view_descriptor_t em_views[] = {
	{
		.view = ESC_MENU_VIEW_MAIN,
		.heading_key = L10N_KEY_MENU_ESCAPE_HEADING,
		.buttons = em_main_buttons,
		.button_count = sizeof(em_main_buttons) / sizeof(em_main_buttons[0])
	},
	{
		.view = ESC_MENU_VIEW_SETTINGS,
		.heading_key = L10N_KEY_MENU_SETTINGS_HEADING,
		.buttons = em_settings_buttons,
		.button_count = sizeof(em_settings_buttons) /
		                sizeof(em_settings_buttons[0])
	},
	{
		.view = ESC_MENU_VIEW_LANGUAGE,
		.heading_key = L10N_KEY_MENU_LANGUAGE_HEADING,
		.buttons = em_language_buttons,
		.button_count = sizeof(em_language_buttons) /
		                sizeof(em_language_buttons[0])
	}
};

_Static_assert(sizeof(em_main_buttons) / sizeof(em_main_buttons[0]) ==
	               ESC_MENU_MAX_BUTTONS,
               "main escape menu exceeds its button capacity");
_Static_assert(sizeof(em_settings_buttons) / sizeof(em_settings_buttons[0]) <=
	               ESC_MENU_MAX_BUTTONS,
               "settings menu exceeds its button capacity");
_Static_assert(sizeof(em_language_buttons) / sizeof(em_language_buttons[0]) <=
	               ESC_MENU_MAX_BUTTONS,
               "language menu exceeds its button capacity");

static em_state_t g_escape_menu_state;

static const em_view_descriptor_t *em_get_view_descriptor(EscapeMenuView view)
{
	for (size_t index = 0;
	     index < sizeof(em_views) / sizeof(em_views[0]); index++) {
		if (em_views[index].view == view) return &em_views[index];
	}
	return NULL;
}

static size_t em_button_count(EscapeMenuView view)
{
	const em_view_descriptor_t *descriptor = em_get_view_descriptor(view);
	return descriptor != NULL ? descriptor->button_count : 0;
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

static bool em_content_box(SDL_Rect menu, SDL_Rect *content)
{
	if (menu.x < 0 || menu.y < 0 || menu.w <= 0 || menu.h <= 0 ||
	    (int64_t)menu.x + menu.w > INT_MAX ||
	    (int64_t)menu.y + menu.h > INT_MAX) {
		return false;
	}
	SDL_Rect relative = dw_get_iface_content_box(
		(SDL_Rect){.w = menu.w, .h = menu.h});
	if (relative.w <= 0 || relative.h <= 0) {
		return false;
	}
	relative.x += menu.x;
	relative.y += menu.y;
	*content = relative;
	return true;
}

static bool em_maximum_button_visual_rect(SDL_Rect stable, SDL_Rect *visual)
{
	return bt_calculate_visual_rect(stable, bt_get_hover_factor(),
	                                bt_get_btn_lift(), visual);
}

static bool em_layout_button(SDL_Rect menu, EscapeMenuView view, size_t index,
	                          SDL_Rect *button)
{
	size_t count = em_button_count(view);
	if (count == 0 || index >= count) {
		return false;
	}

	SDL_Rect content;
	SDL_Rect base = {.w = ESC_MENU_BUTTON_W, .h = ESC_MENU_BUTTON_H};
	SDL_Rect visual;
	if (!em_content_box(menu, &content) ||
	    !em_maximum_button_visual_rect(base, &visual)) {
		return false;
	}
	int group_height = em_button_group_height(view);
	int top = ESC_MENU_VISUAL_SAFE_MARGIN - visual.y;
	int bottom = content.h - group_height - ESC_MENU_VISUAL_SAFE_MARGIN -
	             (visual.y + visual.h - base.h);
	if (content.w < base.w || top > bottom) {
		return false;
	}
	/* Center the stable group where possible, reserving room for the lifted
	 * hover envelope rather than moving controls in response to hover. */
	int group_y = (content.h - group_height) / 2;
	if (group_y < top) group_y = top;
	if (group_y > bottom) group_y = bottom;
	*button = (SDL_Rect){
		.x = content.x + (content.w - ESC_MENU_BUTTON_W) / 2,
		.y = content.y + group_y +
		     (int)index * (ESC_MENU_BUTTON_H + ESC_MENU_BUTTON_SPACE),
		.w = ESC_MENU_BUTTON_W,
		.h = ESC_MENU_BUTTON_H
	};
	return true;
}

/* Checks every view against the shared maximum hover scale/lift, requiring the
 * visual safe margin from the content box on each side. */
static bool em_menu_rect_contains_buttons(SDL_Rect menu)
{
	SDL_Rect content;
	if (!em_content_box(menu, &content)) return false;
	for (size_t view_index = 0;
	     view_index < sizeof(em_views) / sizeof(em_views[0]); view_index++) {
		const em_view_descriptor_t *view = &em_views[view_index];
		for (size_t index = 0; index < view->button_count; index++) {
			SDL_Rect base;
			SDL_Rect visual;
			if (!em_layout_button(menu, view->view, index, &base) ||
			    !em_maximum_button_visual_rect(base, &visual) ||
			    (int64_t)visual.x - content.x < ESC_MENU_VISUAL_SAFE_MARGIN ||
			    (int64_t)visual.y - content.y < ESC_MENU_VISUAL_SAFE_MARGIN ||
			    (int64_t)content.x + content.w - visual.x - visual.w <
			        ESC_MENU_VISUAL_SAFE_MARGIN ||
			    (int64_t)content.y + content.h - visual.y - visual.h <
			        ESC_MENU_VISUAL_SAFE_MARGIN) {
				return false;
			}
		}
	}
	return true;
}

SDL_Rect em_get_menu_rect(void)
{
	SDL_Rect base = {.w = ESC_MENU_BUTTON_W, .h = ESC_MENU_BUTTON_H};
	SDL_Rect visual;
	if (!em_maximum_button_visual_rect(base, &visual)) {
		SDL_Log("Could not calculate escape menu hover envelope");
		return (SDL_Rect){0};
	}
	int left = -visual.x;
	int right = visual.x + visual.w - base.w;
	int horizontal_growth = left > right ? left : right;
	int group_height = ESC_MENU_MAX_BUTTONS * ESC_MENU_BUTTON_H +
	                   (ESC_MENU_MAX_BUTTONS - 1) * ESC_MENU_BUTTON_SPACE;
	int content_height = group_height + 2 * ESC_MENU_CONTENT_MARGIN;
	int minimum_height = group_height + visual.h - base.h +
	                     2 * ESC_MENU_VISUAL_SAFE_MARGIN;
	if (content_height < minimum_height) content_height = minimum_height;
	int outer_height;
	if (!dw_get_iface_outer_height_for_content(content_height, &outer_height)) {
		SDL_Log("Could not calculate escape menu frame height");
		return (SDL_Rect){0};
	}
	SDL_Rect reference = {.w = ESC_MENU_BOX_W, .h = outer_height};
	SDL_Rect content = dw_get_iface_content_box(reference);
	/* The legacy scale expands each side, with asymmetric integer rounding.
	 * Reserve the larger side on both sides to keep base controls centered. */
	int width = base.w + 2 * (horizontal_growth + ESC_MENU_VISUAL_SAFE_MARGIN) +
	            reference.w - content.w;
	if (width < ESC_MENU_BOX_W) width = ESC_MENU_BOX_W;
	SDL_Rect rect;
	if (!dw_get_iface_centered_box(width, outer_height, &rect) ||
	    !em_menu_rect_contains_buttons(rect)) {
		SDL_Log("Escape menu hover bounds do not fit on the logical canvas");
		return (SDL_Rect){0};
	}
	return rect;
}

static SDL_Rect em_button_rect(EscapeMenuView view, size_t index)
{
	SDL_Rect rect;
	if (!em_layout_button(em_get_menu_rect(), view, index, &rect)) {
		return (SDL_Rect){0};
	}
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

static em_snapshot_t em_current_snapshot(void)
{
	return (em_snapshot_t){
		.language = l10n_current_language(),
		.fullscreen = sdl_is_fullscreen(),
		.tutorials_enabled = tr_are_tutorials_enabled()
	};
}

static l10n_key_t em_button_key(EscapeMenuButton button,
	                            const em_snapshot_t *snapshot)
{
	if (snapshot == NULL) return L10N_KEY_COUNT;
	switch (button) {
	case EM_BUTTON_RESUME:
		return L10N_KEY_MENU_ESCAPE_RESUME;
	case EM_BUTTON_FULLSCREEN:
		return snapshot->fullscreen ? L10N_KEY_MENU_ESCAPE_WINDOWED :
			L10N_KEY_MENU_ESCAPE_FULLSCREEN;
	case EM_BUTTON_SETTINGS:
		return L10N_KEY_MENU_ESCAPE_SETTINGS;
	case EM_BUTTON_EXIT:
		return L10N_KEY_MENU_ESCAPE_QUIT;
	case EM_BUTTON_LANGUAGE:
		return L10N_KEY_MENU_ESCAPE_LANGUAGE;
	case EM_BUTTON_TUTORIALS:
		return snapshot->tutorials_enabled ?
			L10N_KEY_MENU_SETTINGS_TUTORIALS_ON :
			L10N_KEY_MENU_SETTINGS_TUTORIALS_OFF;
	case EM_BUTTON_SETTINGS_BACK:
	case EM_BUTTON_BACK:
		return L10N_KEY_NAVIGATION_BACK;
	case EM_BUTTON_LANGUAGE_ENGLISH:
		return L10N_KEY_LANGUAGE_ENGLISH;
	case EM_BUTTON_LANGUAGE_SPANISH:
		return L10N_KEY_LANGUAGE_SPANISH;
	default:
		return L10N_KEY_COUNT;
	}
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

static bool em_build_assets(EscapeMenuView view,
	                        const em_snapshot_t *snapshot,
	                        em_assets_t *assets)
{
	const em_view_descriptor_t *descriptor = em_get_view_descriptor(view);
	size_t count = em_button_count(view);
	l10n_key_t heading_key = descriptor != NULL ?
		descriptor->heading_key : L10N_KEY_COUNT;
	const char *heading = NULL;
	if (snapshot == NULL || count == 0 || heading_key == L10N_KEY_COUNT ||
	    !em_lookup_text(snapshot->language, heading_key, &heading)) {
		return false;
	}

	assets->header = dw_create_text_tex(heading, C_GREY);
	if (assets->header == NULL) {
		SDL_Log("Could not create escape menu heading texture");
		return false;
	}

	for (size_t index = 0; index < count; index++) {
		EscapeMenuButton button_id = descriptor->buttons[index];
		l10n_key_t key = em_button_key(button_id, snapshot);
		const char *text = NULL;
		if (key == L10N_KEY_COUNT ||
		    !em_lookup_text(snapshot->language, key, &text)) {
			return false;
		}

		const iface_btn_t *previous = NULL;
		if (g_escape_menu_state.initialized &&
		    g_escape_menu_state.view == view) {
			previous = g_escape_menu_state.assets.buttons[index];
		}
		bool enabled = previous != NULL ? previous->enabled : true;
		if (button_id == EM_BUTTON_LANGUAGE_ENGLISH) {
			enabled = snapshot->language != L10N_ENGLISH;
		} else if (button_id == EM_BUTTON_LANGUAGE_SPANISH) {
			enabled = snapshot->language != L10N_SPANISH;
		}
		SDL_Rect rect = previous != NULL ? previous->r :
			em_button_rect(view, index);
		if (rect.w <= 0 || rect.h <= 0) {
			SDL_Log("Could not lay out escape menu button");
			return false;
		}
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
	em_snapshot_t snapshot = em_current_snapshot();
	if (!em_build_assets(view, &snapshot, &assets)) {
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(view, &assets);
	return true;
}

static void em_persist_preferences(void)
{
	const char *preference_path = g_escape_menu_state.preference_path;
	if (preference_path == NULL) return;

	char recovered_path[512];
	if (*preference_path == '\0') {
		if (!ax_get_user_data_path(recovered_path, sizeof(recovered_path),
		                           PF_PREFERENCE_FILENAME)) {
			SDL_Log("Preference changed, but the writable preference path could not be resolved");
			return;
		}
		preference_path = recovered_path;
	}

	pf_preferences_t preferences = {
		.language = l10n_current_language(),
		.tutorials_enabled = tr_are_tutorials_enabled()
	};
	pf_status_t status = pf_save_preferences(preference_path, &preferences);
	if (status != PF_OK) {
		SDL_Log("Preference changed, but preferences could not be saved (%s)",
		        pf_status_name(status));
	}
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
	em_snapshot_t snapshot = em_current_snapshot();
	snapshot.language = language;
	if (!em_build_assets(ESC_MENU_VIEW_LANGUAGE, &snapshot, &assets)) {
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
	em_persist_preferences();
	return true;
}

static bool em_apply_tutorial_setting(void)
{
	if (!g_escape_menu_state.initialized ||
	    g_escape_menu_state.view != ESC_MENU_VIEW_SETTINGS) {
		return false;
	}

	bool enabled = !tr_are_tutorials_enabled();
	em_snapshot_t snapshot = em_current_snapshot();
	snapshot.tutorials_enabled = enabled;
	em_assets_t assets = {0};
	if (!em_build_assets(ESC_MENU_VIEW_SETTINGS, &snapshot, &assets)) {
		SDL_Log("Could not stage escape menu tutorial setting");
		em_destroy_assets(&assets);
		return false;
	}

	tr_set_tutorials_enabled(enabled);
	em_commit_assets(ESC_MENU_VIEW_SETTINGS, &assets);
	em_persist_preferences();
	return true;
}

static bool em_get_button_location(EscapeMenuButton button,
	                               EscapeMenuView *view, size_t *index)
{
	if (view == NULL || index == NULL) return false;
	for (size_t descriptor_index = 0;
	     descriptor_index < sizeof(em_views) / sizeof(em_views[0]);
	     descriptor_index++) {
		const em_view_descriptor_t *descriptor = &em_views[descriptor_index];
		for (size_t button_index = 0;
		     button_index < descriptor->button_count; button_index++) {
			if (descriptor->buttons[button_index] == button) {
				*view = descriptor->view;
				*index = button_index;
				return true;
			}
		}
	}
	return false;
}

SDL_Rect em_get_button_rect(EscapeMenuButton button)
{
	EscapeMenuView view;
	size_t index;
	return em_get_button_location(button, &view, &index) ?
		em_button_rect(view, index) : (SDL_Rect){0};
}

static bool em_parent_view(EscapeMenuView view, EscapeMenuView *parent)
{
	if (parent == NULL) return false;
	switch (view) {
	case ESC_MENU_VIEW_LANGUAGE:
		*parent = ESC_MENU_VIEW_SETTINGS;
		return true;
	case ESC_MENU_VIEW_SETTINGS:
		*parent = ESC_MENU_VIEW_MAIN;
		return true;
	case ESC_MENU_VIEW_MAIN:
	default:
		return false;
	}
}

void em_toggle_escape_menu(void)
{
	if (!g_escape_menu_state.initialized) {
		SDL_Log("Cannot toggle escape menu before initialization");
		return;
	}
	EscapeMenuView parent;
	if (em_parent_view(g_escape_menu_state.view, &parent)) {
		if (!em_change_view(parent)) {
			SDL_Log("Could not return to the parent escape menu view");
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

bool em_init_escape_menu(const char *preference_path)
{
	EscapeMenuView view = g_escape_menu_state.initialized ?
		g_escape_menu_state.view : ESC_MENU_VIEW_MAIN;
	em_assets_t assets = {0};
	em_snapshot_t snapshot = em_current_snapshot();
	if (!em_build_assets(view, &snapshot, &assets)) {
		em_destroy_assets(&assets);
		return false;
	}
	em_commit_assets(view, &assets);
	g_escape_menu_state.preference_path = preference_path;
	return true;
}

bool em_refresh_escape_menu_text(void)
{
	if (!g_escape_menu_state.initialized) {
		return false;
	}

	em_assets_t assets = {0};
	em_snapshot_t snapshot = em_current_snapshot();
	if (!em_build_assets(g_escape_menu_state.view, &snapshot, &assets)) {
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

	const em_view_descriptor_t *descriptor =
		em_get_view_descriptor(g_escape_menu_state.view);
	if (descriptor == NULL) return ESC_MENU_NONE;

	for (size_t index = 0; index < descriptor->button_count; index++) {
		EscapeMenuButton button = descriptor->buttons[index];
		Mix_Chunk *sound = button == EM_BUTTON_RESUME ? NULL :
			(button == EM_BUTTON_BACK || button == EM_BUTTON_SETTINGS_BACK) ?
			g_sfx_iface_back_cancel : g_sfx_select;
		if (!bt_chk_rel_iface_btn(g_escape_menu_state.assets.buttons[index],
		                          sound)) {
			continue;
		}

		switch (button) {
		case EM_BUTTON_RESUME:
			em_toggle_escape_menu();
			break;
		case EM_BUTTON_FULLSCREEN: {
			bool was_fullscreen = sdl_is_fullscreen();
			int toggle_result = toggle_fullscreen();
			if ((toggle_result == 0 ||
			     sdl_is_fullscreen() != was_fullscreen) &&
			    !em_refresh_escape_menu_text()) {
				SDL_Log("Could not refresh escape menu text after display-mode change");
			}
			break;
		}
		case EM_BUTTON_SETTINGS:
			if (!em_change_view(ESC_MENU_VIEW_SETTINGS)) {
				SDL_Log("Could not open the escape menu settings");
			}
			break;
		case EM_BUTTON_EXIT:
			return ESC_MENU_EXIT;
		case EM_BUTTON_LANGUAGE:
			if (!em_change_view(ESC_MENU_VIEW_LANGUAGE)) {
				SDL_Log("Could not open the escape menu language selector");
			}
			break;
		case EM_BUTTON_TUTORIALS:
			(void)em_apply_tutorial_setting();
			break;
		case EM_BUTTON_SETTINGS_BACK:
			if (!em_change_view(ESC_MENU_VIEW_MAIN)) {
				SDL_Log("Could not return to the main escape menu");
			}
			break;
		case EM_BUTTON_LANGUAGE_ENGLISH:
			(void)em_apply_language(L10N_ENGLISH);
			break;
		case EM_BUTTON_LANGUAGE_SPANISH:
			(void)em_apply_language(L10N_SPANISH);
			break;
		case EM_BUTTON_BACK:
			if (!em_change_view(ESC_MENU_VIEW_SETTINGS)) {
				SDL_Log("Could not return to escape menu settings");
			}
			break;
		default:
			break;
		}
		return ESC_MENU_NONE;
	}
	return ESC_MENU_NONE;
}
