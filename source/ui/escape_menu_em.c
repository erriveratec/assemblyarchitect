#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <SDL.h>
#include <SDL_mixer.h>
#include "media/audio_au.h"
#include "ui/escape_menu_em.h"
#include "ui/button_bt.h"
#include "draw_dw.h"
#include "dimensions_dm.h"
#include "sdl_config.h"
#include "localization_l10n.h"

static const Uint32 ESC_MENU_BUTTON_W = 340;
static const Uint32 ESC_MENU_BUTTON_H = 60;
static const Uint32 ESC_MENU_BUTTON_SPACE = 12;

bool g_escape_menu = false;

texture_t *g_escape_b1_texture = NULL;
texture_t *g_escape_b2_texture = NULL;
texture_t *g_escape_b3_texture = NULL;
texture_t *g_escape_header_texture = NULL;

iface_btn_t *g_escape_b1 = NULL;
iface_btn_t *g_escape_b2 = NULL;
iface_btn_t *g_escape_b3 = NULL;

typedef struct em_assets_t {
	texture_t *header;
	iface_btn_t *resume;
	iface_btn_t *fullscreen;
	iface_btn_t *exit;
} em_assets_t;

static bool g_escape_menu_initialized;

static SDL_Rect get_escape_b1_box(void);
static SDL_Rect get_escape_b2_box(void);
static SDL_Rect get_escape_b3_box(void);

static SDL_Rect get_escape_b1_box(void)
{
	SDL_Rect mb = dw_get_iface_big_center_box();

	SDL_Rect b;
	b.w = ESC_MENU_BUTTON_W;
	b.h = ESC_MENU_BUTTON_H;
	b.x = mb.x + mb.w/2 - b.w/2;
	b.y = mb.y + mb.h - 3*b.h - 5*(int)ESC_MENU_BUTTON_SPACE;
	return b;
}

static SDL_Rect get_escape_b2_box(void)
{
	SDL_Rect b1 = get_escape_b1_box();

	SDL_Rect b;
	b.w = ESC_MENU_BUTTON_W;
	b.h = ESC_MENU_BUTTON_H;
	b.x = b1.x;
	b.y = b1.y + b.h + (int)ESC_MENU_BUTTON_SPACE;
	return b;
}

static SDL_Rect get_escape_b3_box(void)
{
	SDL_Rect b2 = get_escape_b2_box();

	SDL_Rect b;
	b.w = ESC_MENU_BUTTON_W;
	b.h = ESC_MENU_BUTTON_H;
	b.x = b2.x;
	b.y = b2.y + b.h + (int)ESC_MENU_BUTTON_SPACE;
	return b;
}

static bool em_lookup_text(l10n_key_t key, const char **text)
{
	l10n_result_t result = l10n_lookup_key(key);
	if ((result.status != L10N_OK && result.status != L10N_FALLBACK) ||
	    result.text == NULL || result.text[0] == '\0') {
		SDL_Log("Could not resolve escape menu localization key '%s'",
		        l10n_key_name(key) != NULL ? l10n_key_name(key) : "<invalid>");
		return false;
	}
	*text = result.text;
	return true;
}

static bool em_create_button(iface_btn_t **button, SDL_Rect rect,
	                         l10n_key_t key, const char *text,
	                         const iface_btn_t *previous)
{
	texture_t *texture = dw_create_text_tex(text, C_WHITE);
	if (texture == NULL) {
		SDL_Log("Could not create escape menu text texture for key '%s'",
		        l10n_key_name(key));
		return false;
	}

	iface_btn_t *replacement = bt_create_iface_btn(
		rect, texture, previous != NULL ? previous->enabled : true);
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
	if (assets->exit != NULL) {
		bt_destroy_iface_btn(assets->exit);
	}
	if (assets->fullscreen != NULL) {
		bt_destroy_iface_btn(assets->fullscreen);
	}
	if (assets->resume != NULL) {
		bt_destroy_iface_btn(assets->resume);
	}
	dw_free_texture(assets->header);
	memset(assets, 0, sizeof(*assets));
}

static bool em_build_assets(em_assets_t *assets)
{
	const char *heading = NULL;
	const char *resume = NULL;
	const char *fullscreen = NULL;
	const char *exit = NULL;
	l10n_key_t fullscreen_key = sdl_is_fullscreen() ?
		L10N_KEY_MENU_ESCAPE_WINDOWED : L10N_KEY_MENU_ESCAPE_FULLSCREEN;

	if (!em_lookup_text(L10N_KEY_MENU_ESCAPE_HEADING, &heading) ||
	    !em_lookup_text(L10N_KEY_MENU_ESCAPE_RESUME, &resume) ||
	    !em_lookup_text(fullscreen_key, &fullscreen) ||
	    !em_lookup_text(L10N_KEY_MENU_ESCAPE_QUIT, &exit)) {
		return false;
	}

	assets->header = dw_create_text_tex(heading, C_GREY);
	if (assets->header == NULL) {
		SDL_Log("Could not create escape menu heading texture");
		return false;
	}

	const iface_btn_t *old_resume = g_escape_menu_initialized ? g_escape_b1 : NULL;
	const iface_btn_t *old_fullscreen =
		g_escape_menu_initialized ? g_escape_b2 : NULL;
	const iface_btn_t *old_exit = g_escape_menu_initialized ? g_escape_b3 : NULL;
	SDL_Rect resume_rect = old_resume != NULL ? old_resume->r : get_escape_b1_box();
	SDL_Rect fullscreen_rect = old_fullscreen != NULL ?
		old_fullscreen->r : get_escape_b2_box();
	SDL_Rect exit_rect = old_exit != NULL ? old_exit->r : get_escape_b3_box();

	if (!em_create_button(&assets->resume, resume_rect,
	                      L10N_KEY_MENU_ESCAPE_RESUME, resume, old_resume) ||
	    !em_create_button(&assets->fullscreen, fullscreen_rect,
	                      fullscreen_key, fullscreen, old_fullscreen) ||
	    !em_create_button(&assets->exit, exit_rect,
	                      L10N_KEY_MENU_ESCAPE_QUIT, exit, old_exit)) {
		em_destroy_assets(assets);
		return false;
	}

	return true;
}

static void em_commit_assets(em_assets_t *assets)
{
	em_assets_t previous = {
		.header = g_escape_header_texture,
		.resume = g_escape_b1,
		.fullscreen = g_escape_b2,
		.exit = g_escape_b3
	};

	g_escape_header_texture = assets->header;
	g_escape_b1 = assets->resume;
	g_escape_b2 = assets->fullscreen;
	g_escape_b3 = assets->exit;
	g_escape_b1_texture = g_escape_b1->t;
	g_escape_b2_texture = g_escape_b2->t;
	g_escape_b3_texture = g_escape_b3->t;
	g_escape_menu_initialized = true;
	memset(assets, 0, sizeof(*assets));
	em_destroy_assets(&previous);
}

SDL_Rect em_get_button_rect(EscapeMenuButton button)
{
	switch (button) {
	case EM_BUTTON_RESUME:
		return get_escape_b1_box();
	case EM_BUTTON_FULLSCREEN:
		return get_escape_b2_box();
	case EM_BUTTON_EXIT:
		return get_escape_b3_box();
	default:
		return (SDL_Rect){0};
	}
}

void em_toggle_escape_menu(void)
{
	g_escape_menu = !g_escape_menu;

	if (g_escape_menu == true) {
		if (g_sfx_menu) Mix_PlayChannel(-1, g_sfx_menu, 0);
	} else if (g_escape_menu == false) {
		if (g_sfx_iface_back_cancel) {
			Mix_PlayChannel(-1, g_sfx_iface_back_cancel, 0);
		}
	}
}

bool em_get_escape_state(void)
{
	return g_escape_menu;
}

bool em_owns_frame_input(bool was_active, bool is_active)
{
	return was_active || is_active;
}

bool em_init_escape_menu(void)
{
	em_assets_t assets = {0};
	if (!em_build_assets(&assets)) {
		return false;
	}
	em_commit_assets(&assets);
	return true;
}

bool em_refresh_escape_menu_text(void)
{
	if (!g_escape_menu_initialized) {
		return false;
	}

	em_assets_t assets = {0};
	if (!em_build_assets(&assets)) {
		return false;
	}
	em_commit_assets(&assets);
	return true;
}

void em_destroy_escape_menu(void)
{
	em_assets_t assets = {
		.header = g_escape_header_texture,
		.resume = g_escape_b1,
		.fullscreen = g_escape_b2,
		.exit = g_escape_b3
	};
	g_escape_header_texture = NULL;
	g_escape_b1_texture = NULL;
	g_escape_b2_texture = NULL;
	g_escape_b3_texture = NULL;
	g_escape_b1 = NULL;
	g_escape_b2 = NULL;
	g_escape_b3 = NULL;
	g_escape_menu_initialized = false;
	g_escape_menu = false;
	em_destroy_assets(&assets);
}

void em_render_escape_menu(bool show_menu)
{
	if (show_menu == true) {
		SDL_Rect r = dw_get_iface_big_center_box();
		dw_draw_iface_box(r, g_escape_header_texture);

		bt_draw_iface_btn(g_escape_b1, false, g_sfx_iface_hover);
		bt_draw_iface_btn(g_escape_b2, false, g_sfx_iface_hover);
		bt_draw_iface_btn(g_escape_b3, false, g_sfx_iface_hover);
	}
	return;
}

int em_update_escape_menu(bool show_menu)
{
	int press_btn_state = ESC_MENU_NONE;

	if (show_menu == true) {
		if (bt_chk_rel_iface_btn(g_escape_b1, NULL) == true) {
			em_toggle_escape_menu();
		} else if (bt_chk_rel_iface_btn(g_escape_b2, g_sfx_select) == true) {
			bool was_fullscreen = sdl_is_fullscreen();
			int toggle_result = toggle_fullscreen();
			if ((toggle_result == 0 ||
			     sdl_is_fullscreen() != was_fullscreen) &&
			    !em_refresh_escape_menu_text()) {
				SDL_Log("Could not refresh escape menu text after display-mode change");
			}
		} else if (bt_chk_rel_iface_btn(g_escape_b3, g_sfx_select) == true) {
			press_btn_state = ESC_MENU_EXIT;
		}
	}
	return press_btn_state;
}
