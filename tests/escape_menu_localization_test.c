#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "localization_l10n.h"
#include <SDL_ttf.h>
#include "media/audio_au.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "test_production_font.h"
#include "draw_dw.h"
#include "dimensions_dm.h"
#include "sdl_config.h"
#include "mouse_ms.h"

typedef struct test_texture_t {
	texture_t value;
	char text[128];
	bool alive;
} test_texture_t;

typedef struct asset_snapshot_t {
	texture_t *header;
	iface_btn_t *buttons[4];
} asset_snapshot_t;

enum {
	TEST_TEXTURE_CAPACITY = 512,
	TEST_TEXT_CALL_CAPACITY = 32,
	TEST_MENU_BUTTON_COUNT = 4
};

static test_texture_t textures[TEST_TEXTURE_CAPACITY];
static size_t texture_count;
static char text_calls[TEST_TEXT_CALL_CAPACITY][128];
static size_t text_call_count;
static int fail_text_at = -1;
static size_t freed_texture_count;
static size_t live_button_count;
static int fail_button_at = -1;
static int button_call_count;
static size_t draw_button_count;
static iface_btn_t *clicked_button;
static bool fullscreen;
static bool fail_fullscreen_toggle;
static bool fail_fullscreen_toggle_changes_state;
static char test_language_preference_path[512];
static char test_language_preference_directory[] =
	"/tmp/assembly-menu-language-test.XXXXXX";

static texture_t *test_create_text_tex(const char *text, SDL_Color color);
static void test_free_texture(texture_t *texture);
static void test_draw_iface_box(SDL_Rect rect, texture_t *texture);
static int test_draw_iface_button(iface_btn_t *button, bool blocked,
	                              Mix_Chunk *hover_sound);
static bool test_button_released(iface_btn_t *button, Mix_Chunk *sound);
static iface_btn_t *test_create_iface_button(SDL_Rect rect, texture_t *texture,
	                                         bool enabled);
static void test_destroy_iface_button(iface_btn_t *button);
static int test_toggle_fullscreen(void);
static bool test_is_fullscreen(void);

static void assert_language_file(const char *path, const char *code)
{
	char expected[32];
	int length = snprintf(expected, sizeof(expected), "language = %s\n", code);
	assert(length > 0 && (size_t)length < sizeof(expected));
	FILE *file = fopen(path, "rb");
	assert(file != NULL);
	char actual[32];
	size_t count = fread(actual, 1, sizeof(actual), file);
	assert(!ferror(file));
	assert(fclose(file) == 0);
	assert(count == (size_t)length);
	assert(memcmp(actual, expected, count) == 0);
}

static void assert_saved_preference(const char *language, bool tutorials_enabled)
{
	const char *tutorial_line = tutorials_enabled ? "" :
		"tutorials = disabled\n";
	char expected[64];
	int length = snprintf(expected, sizeof(expected), "language = %s\n%s",
	                      language, tutorial_line);
	assert(length > 0 && (size_t)length < sizeof(expected));
	FILE *file = fopen(test_language_preference_path, "rb");
	assert(file != NULL);
	char actual[64];
	size_t count = fread(actual, 1, sizeof(actual), file);
	assert(!ferror(file));
	assert(fclose(file) == 0);
	assert(count == (size_t)length);
	assert(memcmp(actual, expected, count) == 0);
}



#define dw_create_text_tex test_create_text_tex
#define dw_free_texture test_free_texture
#define dw_draw_iface_box test_draw_iface_box
#define bt_draw_iface_btn test_draw_iface_button
#define bt_chk_rel_iface_btn test_button_released
#define bt_create_iface_btn test_create_iface_button
#define bt_destroy_iface_btn test_destroy_iface_button
#define toggle_fullscreen test_toggle_fullscreen
#define sdl_is_fullscreen test_is_fullscreen
#include "../source/ui/escape_menu_em.c"
#undef sdl_is_fullscreen
#undef toggle_fullscreen
#undef bt_destroy_iface_btn
#undef bt_create_iface_btn
#undef bt_chk_rel_iface_btn
#undef bt_draw_iface_btn
#undef dw_draw_iface_box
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

static bool rect_equal(SDL_Rect first, SDL_Rect second)
{
	return first.x == second.x && first.y == second.y &&
	       first.w == second.w && first.h == second.h;
}

static void test_draw_iface_box(SDL_Rect rect, texture_t *texture)
{
	assert(texture != NULL);
	assert(rect_equal(rect, em_get_menu_rect()));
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
	return button->enabled;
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

static size_t current_button_count(void)
{
	return g_escape_menu_state.view == ESC_MENU_VIEW_MAIN ? 4 : 3;
}

static iface_btn_t *current_button(size_t index)
{
	assert(index < current_button_count());
	return g_escape_menu_state.assets.buttons[index];
}

static asset_snapshot_t snapshot_assets(void)
{
	asset_snapshot_t snapshot = {
		.header = g_escape_menu_state.assets.header
	};
	for (size_t index = 0; index < TEST_MENU_BUTTON_COUNT; index++) {
		snapshot.buttons[index] = g_escape_menu_state.assets.buttons[index];
	}
	return snapshot;
}

static void assert_snapshot_unchanged(asset_snapshot_t snapshot)
{
	assert(g_escape_menu_state.assets.header == snapshot.header);
	for (size_t index = 0; index < TEST_MENU_BUTTON_COUNT; index++) {
		assert(g_escape_menu_state.assets.buttons[index] ==
		       snapshot.buttons[index]);
	}
}

static void assert_texts(EscapeMenuView view, const char *heading,
	                     const char *first, const char *second,
	                     const char *third, const char *fourth)
{
	assert(g_escape_menu_state.view == view);
	assert(strcmp(texture_text(g_escape_menu_state.assets.header), heading) == 0);
	assert(strcmp(texture_text(current_button(0)->t), first) == 0);
	assert(strcmp(texture_text(current_button(1)->t), second) == 0);
	assert(strcmp(texture_text(current_button(2)->t), third) == 0);
	if (fourth != NULL) {
		assert(current_button_count() == 4);
		assert(strcmp(texture_text(current_button(3)->t), fourth) == 0);
	} else {
		assert(current_button_count() == 3);
	}
	assert(count_live_textures() == current_button_count() + 1);
	assert(live_button_count == current_button_count());
}

static EscapeMenuButton button_id(EscapeMenuView view, size_t index)
{
	static const EscapeMenuButton main_buttons[] = {
		EM_BUTTON_RESUME, EM_BUTTON_FULLSCREEN,
		EM_BUTTON_SETTINGS, EM_BUTTON_EXIT
	};
	static const EscapeMenuButton settings_buttons[] = {
		EM_BUTTON_LANGUAGE, EM_BUTTON_TUTORIALS, EM_BUTTON_SETTINGS_BACK
	};
	static const EscapeMenuButton language_buttons[] = {
		EM_BUTTON_LANGUAGE_ENGLISH, EM_BUTTON_LANGUAGE_SPANISH,
		EM_BUTTON_BACK
	};
	switch (view) {
	case ESC_MENU_VIEW_MAIN: return main_buttons[index];
	case ESC_MENU_VIEW_SETTINGS: return settings_buttons[index];
	case ESC_MENU_VIEW_LANGUAGE: return language_buttons[index];
	default: assert(false); return EM_BUTTON_RESUME;
	}
}

static bool rect_inside(SDL_Rect inner, SDL_Rect outer)
{
	return inner.x >= outer.x && inner.y >= outer.y &&
	       inner.x + inner.w <= outer.x + outer.w &&
	       inner.y + inner.h <= outer.y + outer.h;
}

static void assert_menu_labels_fit_standard_text_height(void)
{
	static const l10n_key_t label_keys[] = {
		L10N_KEY_MENU_ESCAPE_RESUME,
		L10N_KEY_MENU_ESCAPE_FULLSCREEN,
		L10N_KEY_MENU_ESCAPE_WINDOWED,
		L10N_KEY_MENU_ESCAPE_LANGUAGE,
		L10N_KEY_MENU_ESCAPE_SETTINGS,
		L10N_KEY_MENU_ESCAPE_QUIT,
		L10N_KEY_MENU_SETTINGS_HEADING,
		L10N_KEY_MENU_SETTINGS_TUTORIALS_ON,
		L10N_KEY_MENU_SETTINGS_TUTORIALS_OFF,
		L10N_KEY_LANGUAGE_ENGLISH,
		L10N_KEY_LANGUAGE_SPANISH,
		L10N_KEY_NAVIGATION_BACK
	};
	const int horizontal_padding = 19;
	const int vertical_padding = 17;
	l10n_language_t previous_language = l10n_current_language();
	SDL_Rect button = em_get_button_rect(EM_BUTTON_RESUME);

	for (int language = L10N_ENGLISH; language <= L10N_SPANISH; language++) {
		assert(l10n_set_language((l10n_language_t)language) == L10N_OK);
		for (size_t index = 0;
		     index < sizeof(label_keys) / sizeof(label_keys[0]); index++) {
			l10n_result_t label = l10n_lookup_key(label_keys[index]);
			assert(label.status == L10N_OK);
			assert(label.text != NULL);

			int text_width = 0;
			int text_height = 0;
			assert(TTF_SizeUTF8(g_font, label.text, &text_width,
			                    &text_height) == 0);
			assert(text_width > 0 && text_height > 0);

			float width_scale =
				(float)(button.w - 2 * horizontal_padding) /
				(float)text_width;
			float height_scale =
				(float)(button.h - 2 * vertical_padding) /
				(float)text_height;
			assert(width_scale >= height_scale);
		}
	}

	assert(l10n_set_language(previous_language) == L10N_OK);
}

static void assert_geometry(EscapeMenuView view)
{
	SDL_Rect box = em_get_menu_rect();
	assert(box.w == 476 && box.h == 410);
	assert(em_menu_rect_contains_buttons(box));
	assert(box.x == (dm_get_logical_width() - box.w) / 2);
	assert(box.y == (dm_get_logical_height() - box.h) / 2);
	assert(box.x >= 0 && box.x + box.w <= dm_get_logical_width());
	assert(box.y >= 0 && box.y + box.h <= dm_get_logical_height());
	SDL_Rect content = dw_get_iface_content_box(box);
	SDL_Rect header = dw_get_iface_header_box(box);
	assert(content.h == 312);
	assert(header.y + header.h <= content.y);
	assert(content.y + content.h <= box.y + box.h);
	size_t count = view == ESC_MENU_VIEW_MAIN ? 4 : 3;
	SDL_Rect previous = {0};
	SDL_Rect previous_visual = {0};
	for (size_t index = 0; index < count; index++) {
		SDL_Rect rect = em_get_button_rect(button_id(view, index));
		SDL_Rect visual;
		assert(bt_calculate_visual_rect(rect, bt_get_hover_factor(),
		                                bt_get_btn_lift(), &visual));
		assert(rect.w == 364 && rect.h == 60);
		assert(rect_inside(rect, content));
		assert(rect.x == content.x + (content.w - rect.w) / 2);
		assert(rect_equal(rect, current_button(index)->r));
		assert(visual.x - content.x >= 12);
		assert(visual.y - content.y >= 12);
		assert(content.x + content.w - visual.x - visual.w >= 12);
		assert(content.y + content.h - visual.y - visual.h >= 12);
		assert(visual.y >= header.y + header.h + 12);
		assert(visual.y + visual.h <= box.y + box.h - 12);
		if (index > 0) {
			assert(rect.y == previous.y + previous.h + 12);
			assert(previous_visual.y + previous_visual.h < visual.y);
		}
		previous = rect;
		previous_visual = visual;
	}
}

static void test_visual_geometry(void)
{
	SDL_Rect base = {.x = 100, .y = 100, .w = 364, .h = 60};
	SDL_Rect visual;
	assert(bt_calculate_visual_rect(base, bt_get_hover_factor(),
	                                bt_get_btn_lift(), &visual));
	assert(rect_equal(visual, (SDL_Rect){79, 93, 407, 67}));
	assert(bt_calculate_visual_rect((SDL_Rect){100, 100, 365, 61},
	                                0.06f, 4, &visual));
	assert(rect_equal(visual, (SDL_Rect){79, 93, 408, 68}));
	assert(bt_calculate_visual_rect(base, 0.0f, 0, &visual));
	assert(rect_equal(visual, base));
	assert(bt_calculate_visual_rect((SDL_Rect){-100, -100, 1, 1},
	                                0.5f, 0, &visual));
	assert(rect_equal(visual, (SDL_Rect){-100, -100, 2, 2}));

	static const struct {
		SDL_Rect base;
		float scale;
		int lift;
	} invalid[] = {
		{{0, 0, 0, 60}, 0.06f, 4},
		{{0, 0, 364, 0}, 0.06f, 4},
		{{0, 0, -1, 60}, 0.06f, 4},
		{{0, 0, 364, -1}, 0.06f, 4},
		{{0, 0, 364, 60}, -0.01f, 4},
		{{0, 0, 364, 60}, NAN, 4},
		{{0, 0, 364, 60}, INFINITY, 4},
		{{0, 0, 364, 60}, FLT_MAX, 4},
		{{0, 0, INT_MAX, 60}, 0.06f, 4},
		{{0, 0, 364, INT_MAX}, 0.06f, 4},
		{{INT_MIN, 0, 364, 60}, 0.06f, 4},
		{{0, INT_MIN, 364, 60}, 0.06f, 4},
		{{INT_MAX - 100, 0, 364, 60}, 0.06f, 4},
		{{0, INT_MAX - 50, 364, 60}, 0.06f, 4},
		{{0, INT_MIN, 364, 60}, 0.0f, 4},
		{{0, 0, 364, 60}, 0.0f, INT_MIN}
	};
	for (size_t index = 0; index < sizeof(invalid) / sizeof(invalid[0]);
	     index++) {
		visual = base;
		assert(!bt_calculate_visual_rect(invalid[index].base,
		                                 invalid[index].scale,
		                                 invalid[index].lift, &visual));
		assert(rect_equal(visual, base));
	}
	assert(!bt_calculate_visual_rect(base, 0.06f, 4, NULL));
	assert(bt_calculate_visual_rect((SDL_Rect){0, 0, INT_MAX, INT_MAX},
	                                0.0f, 0, &visual));
	assert(rect_equal(visual, (SDL_Rect){0, 0, INT_MAX, INT_MAX}));
}

static void test_candidate_menu_containment(void)
{
	assert(!em_menu_rect_contains_buttons((SDL_Rect){100, 100, 448, 410}));
	assert(!em_menu_rect_contains_buttons((SDL_Rect){100, 100, 474, 410}));
	assert(em_menu_rect_contains_buttons((SDL_Rect){100, 100, 475, 410}));
	assert(em_menu_rect_contains_buttons((SDL_Rect){100, 100, 476, 410}));
	assert(em_menu_rect_contains_buttons((SDL_Rect){100, 100, 477, 411}));
	assert(!em_menu_rect_contains_buttons((SDL_Rect){100, 100, 476, 404}));
	assert(em_menu_rect_contains_buttons((SDL_Rect){100, 100, 476, 405}));
	static const SDL_Rect invalid[] = {
		{0, 0, 0, 410}, {0, 0, 476, 0},
		{0, 0, -1, 410}, {0, 0, 476, -1},
		{0, 0, 1, 1}, {-1, 0, 476, 410}, {0, -1, 476, 410},
		{INT_MAX, 0, 476, 410}, {0, INT_MAX, 476, 410}
	};
	for (size_t index = 0; index < sizeof(invalid) / sizeof(invalid[0]);
	     index++) {
		assert(!em_menu_rect_contains_buttons(invalid[index]));
	}
}

static void test_hover_preserves_stable_hit_target(void)
{
	SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(
		0, dm_get_logical_width(), dm_get_logical_height(), 32,
		SDL_PIXELFORMAT_RGBA32);
	assert(surface != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(surface);
	assert(g_renderer != NULL);
	texture_t *label = dw_create_text_tex("TOGGLE FULL SCREEN", C_WHITE);
	assert(label != NULL);
	iface_btn_t button = {.r = em_get_button_rect(EM_BUTTON_FULLSCREEN),
	                      .t = label, .enabled = true};
	SDL_Rect stable = button.r;
	SDL_Rect visual;
	assert(bt_calculate_visual_rect(stable, bt_get_hover_factor(),
	                                bt_get_btn_lift(), &visual));
	static const SDL_Point outside_offsets[] = {
		{-1, 30}, {0, 30}, {364, 30}, {365, 30},
		{182, -1}, {182, 0}, {182, 60}, {182, 61}
	};
	ms_init_mouse();
	for (size_t index = 0;
	     index < sizeof(outside_offsets) / sizeof(outside_offsets[0]); index++) {
		ms_reset_mouse_values();
		SDL_Event event = {.type = SDL_MOUSEMOTION};
		event.motion.x = stable.x + stable.w / 2;
		event.motion.y = stable.y + stable.h / 2;
		ms_mouse_motion_handler(event);
		assert(bt_draw_iface_btn(&button, false, NULL) == BTN_HOVER);
		assert(rect_equal(button.r, stable));
		SDL_Rect sample = {visual.x, visual.y, 1, 1};
		Uint32 pixel = 0;
		assert(SDL_RenderReadPixels(g_renderer, &sample, SDL_PIXELFORMAT_RGBA32,
		                            &pixel, sizeof(pixel)) == 0);
		assert(pixel == SDL_MapRGBA(surface->format, C_WHITE.r, C_WHITE.g,
		                           C_WHITE.b, C_WHITE.a));

		event.motion.x = stable.x + outside_offsets[index].x;
		event.motion.y = stable.y + outside_offsets[index].y;
		ms_mouse_motion_handler(event);
		assert(!bt_chk_hover_iface_btn(&button));
		assert(bt_draw_iface_btn(&button, false, NULL) == BTN_NONE);
		event.type = SDL_MOUSEBUTTONDOWN;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.state = SDL_PRESSED;
		event.button.x = stable.x + outside_offsets[index].x;
		event.button.y = stable.y + outside_offsets[index].y;
		ms_mouse_button_handler(event);
		assert(!bt_chk_mouse_click_iface_btn(&button));
		event.type = SDL_MOUSEBUTTONUP;
		event.button.state = SDL_RELEASED;
		ms_mouse_button_handler(event);
		assert(!bt_chk_rel_iface_btn(&button, NULL));
		assert(rect_equal(button.r, stable));
	}
	assert(visual.x < stable.x && visual.x + visual.w > stable.x + stable.w);
	ms_reset_mouse_values();
	SDL_Event motion = {.type = SDL_MOUSEMOTION};
	motion.motion.x = stable.x + stable.w / 2;
	motion.motion.y = stable.y + stable.h / 2;
	ms_mouse_motion_handler(motion);
	SDL_Event click = {.type = SDL_MOUSEBUTTONDOWN};
	click.button.button = SDL_BUTTON_LEFT;
	click.button.state = SDL_PRESSED;
	click.button.x = motion.motion.x;
	click.button.y = motion.motion.y;
	ms_mouse_button_handler(click);
	assert(bt_chk_mouse_click_iface_btn(&button));
	click.type = SDL_MOUSEBUTTONUP;
	click.button.state = SDL_RELEASED;
	ms_mouse_button_handler(click);
	assert(bt_chk_rel_iface_btn(&button, NULL));
	ms_reset_mouse_values();
	dw_free_texture(label);
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(surface);
}

static void assert_no_assets(void)
{
	assert(!g_escape_menu_state.initialized);
	assert(g_escape_menu_state.assets.header == NULL);
	for (size_t index = 0; index < TEST_MENU_BUTTON_COUNT; index++) {
		assert(g_escape_menu_state.assets.buttons[index] == NULL);
	}
	assert(count_live_textures() == 0);
	assert(live_button_count == 0);
}

static void test_initialization_failures(void)
{
	for (int failure = 0; failure < 5; failure++) {
		reset_text_calls();
		fail_text_at = failure;
		assert(!em_init_escape_menu(test_language_preference_path));
		assert_no_assets();
	}

	for (int failure = 0; failure < 4; failure++) {
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		assert(!em_init_escape_menu(test_language_preference_path));
		fail_button_at = -1;
		assert_no_assets();
	}
}

static void test_refresh_is_transactional(void)
{
	current_button(0)->hovered = true;
	current_button(1)->enabled = false;
	asset_snapshot_t old_assets = snapshot_assets();
	for (int failure = 0; failure < 5; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		fail_text_at = failure;
		assert(!em_init_escape_menu(test_language_preference_path));
		assert_snapshot_unchanged(old_assets);
		assert(freed_texture_count == freed_before + (size_t)failure);
		assert(count_live_textures() == 5);
	}

	for (int failure = 0; failure < 4; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		assert(!em_refresh_escape_menu_text());
		fail_button_at = -1;
		assert_snapshot_unchanged(old_assets);
		assert(freed_texture_count == freed_before + (size_t)(failure + 2));
		assert(count_live_textures() == 5);
		assert(live_button_count == 4);
	}

	reset_text_calls();
	assert(em_refresh_escape_menu_text());
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE FULL SCREEN", "SETTINGS", "EXIT GAME");
	assert(current_button(0)->hovered);
	assert(!current_button(1)->enabled);
	current_button(0)->hovered = false;
	current_button(1)->enabled = true;
}

static void test_menu_navigation_and_language_transactions(void)
{
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	SDL_Rect menu_rect = em_get_menu_rect();
	assert_geometry(ESC_MENU_VIEW_MAIN);
	draw_button_count = 0;
	em_render_escape_menu(true);
	assert(draw_button_count == 4);
	em_render_escape_menu(false);
	assert(draw_button_count == 4);

	em_toggle_escape_menu();
	assert(em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	assert(em_owns_frame_input(false, em_get_escape_state()));

	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	assert_texts(ESC_MENU_VIEW_SETTINGS, "SETTINGS", "LANGUAGE",
	             "TUTORIALS: ON", "BACK", NULL);
	assert_geometry(ESC_MENU_VIEW_SETTINGS);
	assert(rect_equal(menu_rect, em_get_menu_rect()));

	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	assert(rect_equal(menu_rect, em_get_menu_rect()));
	assert_texts(ESC_MENU_VIEW_LANGUAGE, "LANGUAGE", "ENGLISH", "SPANISH",
	             "BACK", NULL);
	assert_geometry(ESC_MENU_VIEW_LANGUAGE);
	assert(!current_button(0)->enabled);
	assert(current_button(1)->enabled);
	assert(current_button(2)->enabled);
	draw_button_count = 0;
	em_render_escape_menu(true);
	assert(draw_button_count == 3);

	size_t calls_before = text_call_count;
	assert(em_apply_language(L10N_ENGLISH));
	assert(text_call_count == calls_before);
	asset_snapshot_t selected_english_assets = snapshot_assets();
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_snapshot_unchanged(selected_english_assets);
	assert(text_call_count == calls_before);
	assert(!em_apply_language((l10n_language_t)99));
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	assert(rect_equal(menu_rect, em_get_menu_rect()));

	asset_snapshot_t english_assets = snapshot_assets();
	for (int failure = 0; failure < 4; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		fail_text_at = failure;
		clicked_button = current_button(1);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		assert(l10n_current_language() == L10N_ENGLISH);
		assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
		assert_snapshot_unchanged(english_assets);
		assert_texts(ESC_MENU_VIEW_LANGUAGE, "LANGUAGE", "ENGLISH", "SPANISH",
		             "BACK", NULL);
		assert(freed_texture_count == freed_before + (size_t)failure);
	}

	for (int failure = 0; failure < 3; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		clicked_button = current_button(1);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		fail_button_at = -1;
		assert(l10n_current_language() == L10N_ENGLISH);
		assert_snapshot_unchanged(english_assets);
		assert(freed_texture_count == freed_before + (size_t)(failure + 2));
		assert(count_live_textures() == 4);
		assert(live_button_count == 3);
	}

	reset_text_calls();
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(rect_equal(menu_rect, em_get_menu_rect()));
	assert_texts(ESC_MENU_VIEW_LANGUAGE, "IDIOMA", "INGLÉS", "ESPAÑOL",
	             "ATRÁS", NULL);
	assert(current_button(0)->enabled);
	assert(!current_button(1)->enabled);
	assert(current_button(2)->enabled);
	assert(strcmp(texture_text(current_button(1)->t), "ESPAÑOL") == 0);

	calls_before = text_call_count;
	assert(em_apply_language(L10N_SPANISH));
	assert(text_call_count == calls_before);
	asset_snapshot_t spanish_assets = snapshot_assets();
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert_snapshot_unchanged(spanish_assets);
	assert(text_call_count == calls_before);
	for (int failure = 0; failure < 4; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		fail_text_at = failure;
		clicked_button = current_button(0);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		assert(l10n_current_language() == L10N_SPANISH);
		assert_snapshot_unchanged(spanish_assets);
		assert_texts(ESC_MENU_VIEW_LANGUAGE, "IDIOMA", "INGLÉS", "ESPAÑOL",
		             "ATRÁS", NULL);
		assert(freed_texture_count == freed_before + (size_t)failure);
	}

	for (int failure = 0; failure < 3; failure++) {
		size_t freed_before = freed_texture_count;
		reset_text_calls();
		button_call_count = 0;
		fail_button_at = failure;
		clicked_button = current_button(0);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		fail_button_at = -1;
		assert(l10n_current_language() == L10N_SPANISH);
		assert_snapshot_unchanged(spanish_assets);
		assert_texts(ESC_MENU_VIEW_LANGUAGE, "IDIOMA", "INGLÉS", "ESPAÑOL",
		             "ATRÁS", NULL);
		assert(freed_texture_count == freed_before + (size_t)(failure + 2));
		assert(count_live_textures() == 4);
		assert(live_button_count == 3);
	}

	fail_text_at = -1;
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_ENGLISH);
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	spanish_assets = snapshot_assets();

	fullscreen = true;
	reset_text_calls();
	fail_text_at = 0;
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	assert_snapshot_unchanged(spanish_assets);

	reset_text_calls();
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	assert_texts(ESC_MENU_VIEW_SETTINGS, "CONFIGURACIÓN", "IDIOMA",
	             "TUTORIALES: ACTIVADOS", "ATRÁS", NULL);
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert_texts(ESC_MENU_VIEW_MAIN, "MENÚ DE PAUSA", "VOLVER AL JUEGO",
	             "CAMBIAR A MODO VENTANA", "CONFIGURACIÓN", "SALIR DEL JUEGO");
	assert_geometry(ESC_MENU_VIEW_MAIN);
	fullscreen = false;
	assert(em_refresh_escape_menu_text());
	assert_texts(ESC_MENU_VIEW_MAIN, "MENÚ DE PAUSA", "VOLVER AL JUEGO",
	             "ACTIVAR PANTALLA COMPLETA", "CONFIGURACIÓN", "SALIR DEL JUEGO");

	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	assert(em_handle_escape_key());
	assert(em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	assert(em_handle_escape_key());
	assert(em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	assert(em_owns_frame_input(true, true));

	em_toggle_escape_menu();
	assert(!em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	em_toggle_escape_menu();
	assert(em_get_escape_state());
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(!em_get_escape_state());
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
}

static void test_fullscreen_and_exit_actions(void)
{
	em_toggle_escape_menu();
	assert(em_get_escape_state());
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(em_refresh_escape_menu_text());
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE FULL SCREEN", "SETTINGS", "EXIT GAME");

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(em_refresh_escape_menu_text());
	assert_texts(ESC_MENU_VIEW_MAIN, "MENÚ DE PAUSA", "VOLVER AL JUEGO",
	             "ACTIVAR PANTALLA COMPLETA", "CONFIGURACIÓN", "SALIR DEL JUEGO");
	fullscreen = true;
	assert(em_refresh_escape_menu_text());
	assert_texts(ESC_MENU_VIEW_MAIN, "MENÚ DE PAUSA", "VOLVER AL JUEGO",
	             "CAMBIAR A MODO VENTANA", "CONFIGURACIÓN", "SALIR DEL JUEGO");
	fullscreen = false;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(em_refresh_escape_menu_text());

	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(fullscreen);
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE WINDOWED MODE", "SETTINGS", "EXIT GAME");

	fail_fullscreen_toggle = true;
	clicked_button = current_button(1);
	size_t calls_before = text_call_count;
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(fullscreen);
	assert(text_call_count == calls_before);

	fail_fullscreen_toggle_changes_state = true;
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(!fullscreen);
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE FULL SCREEN", "SETTINGS", "EXIT GAME");
	fail_fullscreen_toggle = false;
	fail_fullscreen_toggle_changes_state = false;

	clicked_button = current_button(3);
	assert(em_update_escape_menu(true) == ESC_MENU_EXIT);
	assert(em_get_escape_state());
}

static void test_tutorial_toggle_and_persistence(void)
{
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	tr_set_tutorials_enabled(true);
	assert(em_refresh_escape_menu_text());
	em_toggle_escape_menu();
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	assert_texts(ESC_MENU_VIEW_SETTINGS, "SETTINGS", "LANGUAGE",
	             "TUTORIALS: ON", "BACK", NULL);

	asset_snapshot_t old_assets = snapshot_assets();
	for (int failure = 0; failure < 4; failure++) {
		reset_text_calls();
		fail_text_at = failure;
		clicked_button = current_button(1);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		assert(tr_are_tutorials_enabled());
		assert_snapshot_unchanged(old_assets);
		assert_texts(ESC_MENU_VIEW_SETTINGS, "SETTINGS", "LANGUAGE",
		             "TUTORIALS: ON", "BACK", NULL);
	}
	fail_text_at = -1;

	for (int failure = 0; failure < 3; failure++) {
		button_call_count = 0;
		fail_button_at = failure;
		clicked_button = current_button(1);
		assert(em_update_escape_menu(true) == ESC_MENU_NONE);
		fail_button_at = -1;
		assert(tr_are_tutorials_enabled());
		assert_snapshot_unchanged(old_assets);
	}

	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(!tr_are_tutorials_enabled());
	assert_texts(ESC_MENU_VIEW_SETTINGS, "SETTINGS", "LANGUAGE",
	             "TUTORIALS: OFF", "BACK", NULL);
	assert_saved_preference("en", false);

	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert_saved_preference("es", false);
	assert_texts(ESC_MENU_VIEW_LANGUAGE, "IDIOMA", "INGLÉS", "ESPAÑOL",
	             "ATRÁS", NULL);
	assert(em_handle_escape_key());
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	assert_texts(ESC_MENU_VIEW_SETTINGS, "CONFIGURACIÓN", "IDIOMA",
	             "TUTORIALES: DESACTIVADOS", "ATRÁS", NULL);

	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(tr_are_tutorials_enabled());
	assert_texts(ESC_MENU_VIEW_SETTINGS, "CONFIGURACIÓN", "IDIOMA",
	             "TUTORIALES: ACTIVADOS", "ATRÁS", NULL);
	assert_saved_preference("es", true);
	assert(em_handle_escape_key());
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	assert(em_handle_escape_key());
	assert(!em_get_escape_state());

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(em_refresh_escape_menu_text());
}

static void test_lifecycle_and_unavailable_language(void)
{
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_SETTINGS);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	em_destroy_escape_menu();
	assert_no_assets();
	em_destroy_escape_menu();
	assert_no_assets();

	assert(em_init_escape_menu(test_language_preference_path));
	assert(em_get_menu_view() == ESC_MENU_VIEW_MAIN);
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE FULL SCREEN", "SETTINGS", "EXIT GAME");
	em_toggle_escape_menu();
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	asset_snapshot_t localized_assets = snapshot_assets();
	l10n_shutdown();
	assert(!em_apply_language(L10N_ENGLISH));
	assert_snapshot_unchanged(localized_assets);
	em_destroy_escape_menu();
	assert_no_assets();

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(em_init_escape_menu(test_language_preference_path));
	em_destroy_escape_menu();

	l10n_shutdown();
	assert(l10n_init("data/locales/en.cfg",
	                 "/nonexistent/assembly-language-catalog.cfg") == L10N_OK);
	assert(em_init_escape_menu(test_language_preference_path));
	em_toggle_escape_menu();
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	assert(current_button(1)->enabled);
	asset_snapshot_t english_assets = snapshot_assets();
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_snapshot_unchanged(english_assets);
	assert_texts(ESC_MENU_VIEW_LANGUAGE, "LANGUAGE", "ENGLISH", "SPANISH",
	             "BACK", NULL);

	em_destroy_escape_menu();
	assert_no_assets();
	l10n_shutdown();

	char failed_preference_path[512];
	int path_length = snprintf(failed_preference_path,
	                           sizeof(failed_preference_path),
	                           "%s/missing/preferences.cfg",
	                           test_language_preference_directory);
	assert(path_length > 0 &&
	       (size_t)path_length < sizeof(failed_preference_path));
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(em_init_escape_menu(failed_preference_path));
	em_toggle_escape_menu();
	clicked_button = current_button(2);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(access(failed_preference_path, F_OK) != 0);
	char failed_preference_directory[512];
	path_length = snprintf(failed_preference_directory,
	                       sizeof(failed_preference_directory),
	                       "%s/missing", test_language_preference_directory);
	assert(path_length > 0 &&
	       (size_t)path_length < sizeof(failed_preference_directory));
	assert(mkdir(failed_preference_directory, 0700) == 0);
	clicked_button = current_button(0);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_language_file(failed_preference_path, "en");
	clicked_button = current_button(1);
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	assert(l10n_current_language() == L10N_SPANISH);
	assert_language_file(failed_preference_path, "es");
	em_destroy_escape_menu();
	assert_no_assets();
	assert(remove(failed_preference_path) == 0);
	assert(rmdir(failed_preference_directory) == 0);
	l10n_shutdown();
}

int main(void)
{
	assert(mkdtemp(test_language_preference_directory) != NULL);
	int preference_path_length = snprintf(
		test_language_preference_path, sizeof(test_language_preference_path),
		"%s/preferences.cfg", test_language_preference_directory);
	assert(preference_path_length > 0 &&
	       (size_t)preference_path_length <
		       sizeof(test_language_preference_path));
	assert(EM_BUTTON_RESUME == 0);
	assert(EM_BUTTON_FULLSCREEN == 1);
	assert(EM_BUTTON_EXIT == 2);
	assert(ESC_MENU_NONE == 0);
	assert(ESC_MENU_RESUME == 1);
	assert(ESC_MENU_FULLSCREEN == 2);
	assert(ESC_MENU_EXIT == 3);
	assert(!em_refresh_escape_menu_text());
	assert(!em_init_escape_menu(test_language_preference_path));
	em_toggle_escape_menu();
	assert(!em_get_escape_state());
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_font = test_open_production_font();
	assert(g_font != NULL);
	test_visual_geometry();
	test_candidate_menu_containment();
	test_hover_preserves_stable_hit_target();
	test_initialization_failures();

	reset_text_calls();
	button_call_count = 0;
	fail_button_at = -1;
	assert(em_init_escape_menu(test_language_preference_path));
	assert_texts(ESC_MENU_VIEW_MAIN, "ESC MENU", "RETURN TO GAME",
	             "TOGGLE FULL SCREEN", "SETTINGS", "EXIT GAME");
	assert_geometry(ESC_MENU_VIEW_MAIN);
	assert_menu_labels_fit_standard_text_height();
	test_refresh_is_transactional();
	test_menu_navigation_and_language_transactions();
	test_tutorial_toggle_and_persistence();
	test_fullscreen_and_exit_actions();
	test_lifecycle_and_unavailable_language();

	assert(!em_refresh_escape_menu_text());
	em_destroy_escape_menu();
	assert_no_assets();
	TTF_CloseFont(g_font);
	g_font = NULL;
	TTF_Quit();
	SDL_Quit();
	remove(test_language_preference_path);
	assert(rmdir(test_language_preference_directory) == 0);
	puts("escape menu localization tests passed");
	return 0;
}
