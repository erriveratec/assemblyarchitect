#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "localization_l10n.h"
#include "media/audio_au.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "draw_dw.h"
#include "sdl_config.h"

typedef struct test_texture_t {
	texture_t value;
	char text[128];
	bool alive;
} test_texture_t;

enum {
	TEST_TEXTURE_CAPACITY = 256,
	TEST_TEXT_CALL_CAPACITY = 16
};

static test_texture_t textures[TEST_TEXTURE_CAPACITY];
static size_t texture_count;
static char text_calls[TEST_TEXT_CALL_CAPACITY][128];
static size_t text_call_count;
static int fail_text_at = -1;
static size_t freed_texture_count;
static size_t live_button_count;
static size_t destroyed_button_count;
static int fail_button_at = -1;
static int button_call_count;
static size_t draw_button_count;
static iface_btn_t *clicked_button;
static bool fullscreen;
static bool fail_fullscreen_toggle;
static bool fail_fullscreen_toggle_changes_state;

static texture_t *test_create_text_tex(const char *text, SDL_Color color);
static void test_free_texture(texture_t *texture);
static SDL_Rect test_iface_box(void);
static void test_draw_iface_box(SDL_Rect rect, texture_t *texture);
static int test_draw_iface_button(iface_btn_t *button, bool blocked,
	                              Mix_Chunk *hover_sound);
static bool test_button_released(iface_btn_t *button, Mix_Chunk *sound);
static iface_btn_t *test_create_iface_button(SDL_Rect rect, texture_t *texture,
	                                         bool enabled);
static void test_destroy_iface_button(iface_btn_t *button);
static int test_toggle_fullscreen(void);
static bool test_is_fullscreen(void);
static int test_play_channel(int channel, Mix_Chunk *chunk, int loops);

static bool rect_equal(SDL_Rect left, SDL_Rect right)
{
	return left.x == right.x && left.y == right.y &&
	       left.w == right.w && left.h == right.h;
}

#define dw_create_text_tex test_create_text_tex
#define dw_free_texture test_free_texture
#define dw_get_iface_big_center_box test_iface_box
#define dw_draw_iface_box test_draw_iface_box
#define bt_draw_iface_btn test_draw_iface_button
#define bt_chk_rel_iface_btn test_button_released
#define bt_create_iface_btn test_create_iface_button
#define bt_destroy_iface_btn test_destroy_iface_button
#define toggle_fullscreen test_toggle_fullscreen
#define sdl_is_fullscreen test_is_fullscreen
#define Mix_PlayChannel test_play_channel
#include "../source/ui/escape_menu_em.c"
#undef Mix_PlayChannel
#undef sdl_is_fullscreen
#undef toggle_fullscreen
#undef bt_destroy_iface_btn
#undef bt_create_iface_btn
#undef bt_chk_rel_iface_btn
#undef bt_draw_iface_btn
#undef dw_draw_iface_box
#undef dw_get_iface_big_center_box
#undef dw_free_texture
#undef dw_create_text_tex

static texture_t *test_create_text_tex(const char *text, SDL_Color color)
{
	(void)color;
	assert(text != NULL);
	assert(strlen(text) < sizeof(text_calls[0]));
	strcpy(text_calls[text_call_count % TEST_TEXT_CALL_CAPACITY], text);
	if ((int)text_call_count++ == fail_text_at) {
		return NULL;
	}

	assert(texture_count < TEST_TEXTURE_CAPACITY);
	test_texture_t *entry = &textures[texture_count++];
	entry->value.w = (int)strlen(text);
	entry->value.h = 1;
	entry->value.texture = NULL;
	strcpy(entry->text, text);
	entry->alive = true;
	return &entry->value;
}

static void test_free_texture(texture_t *texture)
{
	if (texture == NULL) {
		return;
	}
	for (size_t index = 0; index < texture_count; index++) {
		if (&textures[index].value == texture) {
			assert(textures[index].alive);
			textures[index].alive = false;
			freed_texture_count++;
			return;
		}
	}
	assert(false && "texture was not created by this test");
}

static SDL_Rect test_iface_box(void)
{
	return (SDL_Rect){.x = 300, .y = 250, .w = 420, .h = 330};
}

static void test_draw_iface_box(SDL_Rect rect, texture_t *texture)
{
	(void)rect;
	assert(texture != NULL);
}

static int test_draw_iface_button(iface_btn_t *button, bool blocked,
	                              Mix_Chunk *hover_sound)
{
	(void)blocked;
	(void)hover_sound;
	assert(button != NULL);
	draw_button_count++;
	return 0;
}

static bool test_button_released(iface_btn_t *button, Mix_Chunk *sound)
{
	(void)sound;
	if (clicked_button != button) {
		return false;
	}
	clicked_button = NULL;
	return true;
}

static iface_btn_t *test_create_iface_button(SDL_Rect rect, texture_t *texture,
	                                         bool enabled)
{
	int index = button_call_count++;
	if (index == fail_button_at) {
		return NULL;
	}
	iface_btn_t *button = malloc(sizeof(*button));
	assert(button != NULL);
	*button = (iface_btn_t){
		.r = rect,
		.t = texture,
		.enabled = enabled,
		.hovered = false
	};
	live_button_count++;
	return button;
}

static void test_destroy_iface_button(iface_btn_t *button)
{
	assert(button != NULL);
	test_free_texture(button->t);
	assert(live_button_count > 0);
	live_button_count--;
	destroyed_button_count++;
	free(button);
}

static int test_toggle_fullscreen(void)
{
	if (fail_fullscreen_toggle) {
		if (fail_fullscreen_toggle_changes_state) {
			fullscreen = !fullscreen;
		}
		return -1;
	}
	fullscreen = !fullscreen;
	return 0;
}

static bool test_is_fullscreen(void)
{
	return fullscreen;
}

static int test_play_channel(int channel, Mix_Chunk *chunk, int loops)
{
	(void)channel;
	(void)chunk;
	(void)loops;
	return 0;
}

static size_t count_live_textures(void)
{
	size_t count = 0;
	for (size_t index = 0; index < texture_count; index++) {
		if (textures[index].alive) {
			count++;
		}
	}
	return count;
}

static const char *texture_text(const texture_t *texture)
{
	for (size_t index = 0; index < texture_count; index++) {
		if (&textures[index].value == texture) {
			assert(textures[index].alive);
			return textures[index].text;
		}
	}
	assert(false && "texture was not created by this test");
	return NULL;
}

static void reset_text_calls(void)
{
	text_call_count = 0;
	fail_text_at = -1;
}

static void assert_text_calls(const char *heading, const char *resume,
	                          const char *fullscreen_text, const char *exit)
{
	assert(text_call_count >= 4);
	size_t first_call = text_call_count - 4;
	assert(strcmp(text_calls[first_call % TEST_TEXT_CALL_CAPACITY], heading) == 0);
	assert(strcmp(text_calls[(first_call + 1) % TEST_TEXT_CALL_CAPACITY], resume) == 0);
	assert(strcmp(text_calls[(first_call + 2) % TEST_TEXT_CALL_CAPACITY],
	              fullscreen_text) == 0);
	assert(strcmp(text_calls[(first_call + 3) % TEST_TEXT_CALL_CAPACITY], exit) == 0);
	assert(strcmp(texture_text(g_escape_header_texture), heading) == 0);
	assert(strcmp(texture_text(g_escape_b1_texture), resume) == 0);
	assert(strcmp(texture_text(g_escape_b2_texture), fullscreen_text) == 0);
	assert(strcmp(texture_text(g_escape_b3_texture), exit) == 0);
}

static void assert_no_menu_assets(void)
{
	assert(g_escape_header_texture == NULL);
	assert(g_escape_b1_texture == NULL);
	assert(g_escape_b2_texture == NULL);
	assert(g_escape_b3_texture == NULL);
	assert(g_escape_b1 == NULL && g_escape_b2 == NULL && g_escape_b3 == NULL);
	assert(count_live_textures() == 0);
	assert(live_button_count == 0);
}

static void test_initialization_failures(void)
{
	for (int failure = 0; failure < 4; failure++) {
		reset_text_calls();
		fail_text_at = failure;
		assert(!em_init_escape_menu());
		assert_no_menu_assets();
	}

	for (int failure = 0; failure < 3; failure++) {
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		assert(!em_init_escape_menu());
		fail_button_at = -1;
		assert_no_menu_assets();
	}
}

static void test_refresh_is_transactional(void)
{
	texture_t *old_header = g_escape_header_texture;
	texture_t *old_resume = g_escape_b1_texture;
	texture_t *old_fullscreen = g_escape_b2_texture;
	texture_t *old_exit = g_escape_b3_texture;
	iface_btn_t *old_resume_button = g_escape_b1;
	iface_btn_t *old_fullscreen_button = g_escape_b2;
	iface_btn_t *old_exit_button = g_escape_b3;

	for (int failure = 0; failure < 4; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		fail_text_at = failure;
		assert(!em_init_escape_menu());
		assert(g_escape_header_texture == old_header);
		assert(g_escape_b1_texture == old_resume);
		assert(g_escape_b2_texture == old_fullscreen);
		assert(g_escape_b3_texture == old_exit);
		assert(g_escape_b1 == old_resume_button);
		assert(g_escape_b2 == old_fullscreen_button);
		assert(g_escape_b3 == old_exit_button);
		assert(freed_texture_count == freed_before + (size_t)failure);
		assert(count_live_textures() == 4);
	}

	reset_text_calls();
	assert(em_init_escape_menu());
	assert_text_calls("ESC MENU", "RETURN TO GAME", "TOGGLE FULL SCREEN",
	                  "EXIT GAME");
	old_header = g_escape_header_texture;
	old_resume = g_escape_b1_texture;
	old_fullscreen = g_escape_b2_texture;
	old_exit = g_escape_b3_texture;
	old_resume_button = g_escape_b1;
	old_fullscreen_button = g_escape_b2;
	old_exit_button = g_escape_b3;

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	for (int failure = 0; failure < 4; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		fail_text_at = failure;
		assert(!em_refresh_escape_menu_text());
		assert(g_escape_header_texture == old_header);
		assert(g_escape_b1_texture == old_resume);
		assert(g_escape_b2_texture == old_fullscreen);
		assert(g_escape_b3_texture == old_exit);
		assert(g_escape_b1 == old_resume_button);
		assert(g_escape_b2 == old_fullscreen_button);
		assert(g_escape_b3 == old_exit_button);
		assert(strcmp(texture_text(g_escape_header_texture), "ESC MENU") == 0);
		assert(strcmp(texture_text(g_escape_b2_texture),
		              "TOGGLE FULL SCREEN") == 0);
		assert(freed_texture_count == freed_before + (size_t)failure);
		assert(count_live_textures() == 4);
	}

	for (int failure = 0; failure < 3; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		assert(!em_refresh_escape_menu_text());
		fail_button_at = -1;
		assert(g_escape_header_texture == old_header);
		assert(g_escape_b1_texture == old_resume);
		assert(g_escape_b2_texture == old_fullscreen);
		assert(g_escape_b3_texture == old_exit);
		assert(g_escape_b1 == old_resume_button);
		assert(g_escape_b2 == old_fullscreen_button);
		assert(g_escape_b3 == old_exit_button);
		assert(freed_texture_count == freed_before + (size_t)(failure + 2));
		assert(count_live_textures() == 4);
		assert(live_button_count == 3);
	}

	reset_text_calls();
	assert(em_refresh_escape_menu_text());
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "ACTIVAR PANTALLA COMPLETA", "SALIR DEL JUEGO");
}

static void test_labels_geometry_and_actions(void)
{
	SDL_Rect resume_rect = em_get_button_rect(EM_BUTTON_RESUME);
	SDL_Rect fullscreen_rect = em_get_button_rect(EM_BUTTON_FULLSCREEN);
	SDL_Rect exit_rect = em_get_button_rect(EM_BUTTON_EXIT);
	SDL_Rect resume_button_rect = g_escape_b1->r;
	SDL_Rect fullscreen_button_rect = g_escape_b2->r;
	SDL_Rect exit_button_rect = g_escape_b3->r;
	assert(EM_BUTTON_RESUME == 0);
	assert(EM_BUTTON_FULLSCREEN == 1);
	assert(EM_BUTTON_EXIT == 2);
	assert(ESC_MENU_NONE == 0);
	assert(ESC_MENU_RESUME == 1);
	assert(ESC_MENU_FULLSCREEN == 2);
	assert(ESC_MENU_EXIT == 3);

	assert(em_get_escape_state());
	g_escape_b1->hovered = true;
	g_escape_b2->enabled = false;
	assert(em_refresh_escape_menu_text());
	assert(em_get_escape_state());
	assert(g_escape_b1->hovered);
	assert(!g_escape_b2->enabled);
	assert(rect_equal(resume_rect, em_get_button_rect(EM_BUTTON_RESUME)));
	assert(rect_equal(fullscreen_rect, em_get_button_rect(EM_BUTTON_FULLSCREEN)));
	assert(rect_equal(exit_rect, em_get_button_rect(EM_BUTTON_EXIT)));
	assert(rect_equal(resume_button_rect, g_escape_b1->r));
	assert(rect_equal(fullscreen_button_rect, g_escape_b2->r));
	assert(rect_equal(exit_button_rect, g_escape_b3->r));

	draw_button_count = 0;
	em_render_escape_menu(true);
	assert(draw_button_count == 3);
	em_render_escape_menu(false);
	assert(draw_button_count == 3);

	clicked_button = g_escape_b1;
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(!em_get_escape_state());
	em_toggle_escape_menu();
	assert(em_get_escape_state());

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	g_escape_b2->enabled = true;
	assert(em_refresh_escape_menu_text());
	assert_text_calls("ESC MENU", "RETURN TO GAME", "TOGGLE FULL SCREEN",
	                  "EXIT GAME");
	fullscreen = true;
	assert(em_refresh_escape_menu_text());
	assert_text_calls("ESC MENU", "RETURN TO GAME", "TOGGLE WINDOWED MODE",
	                  "EXIT GAME");
	fullscreen = false;
	assert(em_refresh_escape_menu_text());
	assert_text_calls("ESC MENU", "RETURN TO GAME", "TOGGLE FULL SCREEN",
	                  "EXIT GAME");

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(em_refresh_escape_menu_text());
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "ACTIVAR PANTALLA COMPLETA", "SALIR DEL JUEGO");
	fullscreen = true;
	assert(em_refresh_escape_menu_text());
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "CAMBIAR A MODO VENTANA", "SALIR DEL JUEGO");
	fullscreen = false;
	assert(em_refresh_escape_menu_text());
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "ACTIVAR PANTALLA COMPLETA", "SALIR DEL JUEGO");

	clicked_button = g_escape_b2;
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(fullscreen);
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "CAMBIAR A MODO VENTANA", "SALIR DEL JUEGO");
	fail_fullscreen_toggle = true;
	clicked_button = g_escape_b2;
	size_t calls_before = text_call_count;
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(fullscreen);
	assert(text_call_count == calls_before);
	fail_fullscreen_toggle = false;

	fail_fullscreen_toggle = true;
	fail_fullscreen_toggle_changes_state = true;
	clicked_button = g_escape_b2;
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(!fullscreen);
	assert_text_calls("MENÚ DE PAUSA", "VOLVER AL JUEGO",
	                  "ACTIVAR PANTALLA COMPLETA", "SALIR DEL JUEGO");
	fail_fullscreen_toggle = false;
	fail_fullscreen_toggle_changes_state = false;

	clicked_button = g_escape_b3;
	assert(em_update_escape_menu(true) == ESC_MENU_EXIT);
	assert(em_get_escape_state());
}

int main(void)
{
	assert(!em_refresh_escape_menu_text());
	assert(!em_init_escape_menu());
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(!em_refresh_escape_menu_text());
	test_initialization_failures();

	reset_text_calls();
	button_call_count = 0;
	fail_button_at = -1;
	assert(em_init_escape_menu());
	assert_text_calls("ESC MENU", "RETURN TO GAME", "TOGGLE FULL SCREEN",
	                  "EXIT GAME");
	assert(count_live_textures() == 4);
	assert(live_button_count == 3);
	em_toggle_escape_menu();
	assert(em_get_escape_state());

	test_refresh_is_transactional();
	test_labels_geometry_and_actions();

	em_destroy_escape_menu();
	assert_no_menu_assets();
	assert(!em_refresh_escape_menu_text());
	em_destroy_escape_menu();
	assert_no_menu_assets();

	assert(em_init_escape_menu());
	texture_t *retained_header = g_escape_header_texture;
	texture_t *retained_resume = g_escape_b1_texture;
	texture_t *retained_fullscreen = g_escape_b2_texture;
	texture_t *retained_exit = g_escape_b3_texture;
	l10n_shutdown();
	assert(!em_refresh_escape_menu_text());
	assert(g_escape_header_texture == retained_header);
	assert(g_escape_b1_texture == retained_resume);
	assert(g_escape_b2_texture == retained_fullscreen);
	assert(g_escape_b3_texture == retained_exit);
	em_destroy_escape_menu();
	assert_no_menu_assets();
	puts("escape menu localization tests passed");
	return 0;
}
