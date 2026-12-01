#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <SDL.h>
#include <SDL_ttf.h>

#include "aux.h"
#include "dimensions_dm.h"
#include "draw_dw.h"
#include "levels_lv.h"
#include "localization_l10n.h"
#include "mouse_ms.h"
#include "sdl_config.h"
#include "test_production_font.h"
#include "ui/button_bt.h"
#include "ui/screens/screen_common_sc.h"

static int texture_calls;
static int measurement_calls;
static int button_calls;
static int fail_texture_call = -1;
static int fail_measurement_call = -1;
static int fail_button_call = -1;
static bool button_creation_order_valid = true;
static char rendered_labels[5][512];

static texture_t *test_create_text_tex(const char *text, SDL_Color color)
{
	int call = texture_calls++;
	if (call < 5) {
		int length = snprintf(rendered_labels[call],
		                      sizeof(rendered_labels[call]), "%s", text);
		assert(length >= 0 && (size_t)length < sizeof(rendered_labels[call]));
	}
	if (call == fail_texture_call) {
		return NULL;
	}
	return dw_create_text_tex(text, color);
}

static int test_texture_width(int height, texture_t *texture)
{
	int call = measurement_calls++;
	if (call == fail_measurement_call) {
		return 0;
	}
	return ax_get_texture_w_fit_h(height, texture);
}

static btn_t *test_create_button(SDL_Rect bounds, texture_t *texture)
{
	if (texture_calls < 5 || measurement_calls < 5) {
		button_creation_order_valid = false;
	}
	int call = button_calls++;
	if (call == fail_button_call) {
		return NULL;
	}
	return bt_create_btn(bounds, texture);
}

#define dw_create_text_tex test_create_text_tex
#define ax_get_texture_w_fit_h test_texture_width
#define bt_create_btn test_create_button
#include "../source/ui/screens/select_sector_ss.c"
#undef bt_create_btn
#undef ax_get_texture_w_fit_h
#undef dw_create_text_tex

typedef struct fixture_t {
	char path[64];
} fixture_t;

typedef struct button_state_t {
	bool enabled;
	bool hovered;
	bool animated;
	bool anim_dir;
	int anim_state;
	bool rect;
} button_state_t;

static void reset_test_doubles(void)
{
	texture_calls = 0;
	measurement_calls = 0;
	button_calls = 0;
	fail_texture_call = -1;
	fail_measurement_call = -1;
	fail_button_call = -1;
	button_creation_order_valid = true;
	memset(rendered_labels, 0, sizeof(rendered_labels));
}

static fixture_t modify_catalog(const char *source_path, const char *key,
	                            const char *replacement, size_t replacement_size)
{
	FILE *source = fopen(source_path, "rb");
	assert(source != NULL);

	fixture_t fixture = {"/tmp/assembly-sector-catalog-XXXXXX"};
	int descriptor = mkstemp(fixture.path);
	assert(descriptor >= 0);
	FILE *output = fdopen(descriptor, "wb");
	assert(output != NULL);

	char line[1024];
	bool found = false;
	size_t key_length = strlen(key);
	while (fgets(line, sizeof(line), source) != NULL) {
		if (strncmp(line, key, key_length) == 0 &&
		    line[key_length] == ' ') {
			found = true;
			if (replacement == NULL) {
				continue;
			}
			assert(fprintf(output, "%s = ", key) > 0);
			assert(fwrite(replacement, 1, replacement_size, output) ==
			       replacement_size);
			assert(fputc('\n', output) != EOF);
			continue;
		}
		assert(fputs(line, output) >= 0);
	}
	assert(found);
	assert(!ferror(source));
	assert(fclose(source) == 0);
	assert(fclose(output) == 0);
	return fixture;
}

static void discard_catalog(fixture_t *fixture)
{
	assert(unlink(fixture->path) == 0);
}

static const char *heading_for_language(l10n_language_t language)
{
	const char *heading = NULL;
	assert(sc_lookup_text_for_language(
		language, L10N_KEY_SCREEN_SECTOR_HEADING, &heading));
	return heading;
}

static void assert_synthetic_layout(int canvas_width,
	                                const int widths[5],
	                                int expected_maximum)
{
	SDL_Rect container = {.x = 800, .y = 300, .w = 1280, .h = 55};
	SDL_Rect bounds[5] = {0};
	assert(calculate_sector_bounds(container, canvas_width,
	                               dm_get_logical_height(), widths, bounds));

	int list_left = (canvas_width - expected_maximum) / 2;
	int right_space = canvas_width - list_left - expected_maximum;
	assert(abs(list_left - right_space) <= 1);
	for (size_t index = 0; index < 5; index++) {
		assert(bounds[index].x == list_left);
		assert(bounds[index].w == widths[index]);
		assert(bounds[index].y ==
		       container.y + (int)index *
		       (container.h + get_sector_btn_spacing()));
		assert(bounds[index].x >= 0);
		assert(bounds[index].x + bounds[index].w <= canvas_width);
		assert(bounds[index].y >= 0);
		assert(bounds[index].y + bounds[index].h <= dm_get_logical_height());
		if (index > 0) {
			assert(bounds[index - 1].y + bounds[index - 1].h <=
			       bounds[index].y);
		}
	}
}

static void test_geometry_helper(void)
{
	const int first_widest[5] = {400, 200, 300, 150, 250};
	const int middle_widest[5] = {200, 300, 450, 150, 250};
	const int tied_widest[5] = {200, 450, 300, 150, 450};
	const int odd_canvas[5] = {100, 500, 300, 150, 250};
	const int too_wide[5] = {1921, 200, 300, 150, 250};
	const int invalid_width[5] = {400, 200, 0, 150, 250};

	assert_synthetic_layout(dm_get_logical_width(), first_widest, 400);
	assert_synthetic_layout(dm_get_logical_width(), middle_widest, 450);
	assert_synthetic_layout(dm_get_logical_width(), tied_widest, 450);
	assert_synthetic_layout(dm_get_logical_width() + 1, odd_canvas, 500);

	SDL_Rect container = {.x = 0, .y = 300, .w = 1280, .h = 55};
	SDL_Rect bounds[5] = {0};
	assert(!calculate_sector_bounds(container, dm_get_logical_width(),
	                                dm_get_logical_height(), too_wide, bounds));
	assert(!calculate_sector_bounds(container, dm_get_logical_width(),
	                                dm_get_logical_height(), invalid_width,
	                                bounds));
	container.y = 900;
	assert(!calculate_sector_bounds(container, dm_get_logical_width(),
	                                dm_get_logical_height(), first_widest,
	                                bounds));
}

static void assert_list_layout(btn_t *const buttons[5], const char *heading)
{
	SDL_Rect container = get_sector_btn_box(heading);
	int logical_width = dm_get_logical_width();
	int maximum_width = 0;
	int first_x = buttons[0]->r.x;
	bool widths_differ = false;

	for (size_t index = 0; index < 5; index++) {
		assert(buttons[index] != NULL && buttons[index]->t != NULL);
		assert(buttons[index]->r.x == first_x);
		assert(buttons[index]->r.w ==
		       ax_get_texture_w_fit_h(container.h, buttons[index]->t));
		assert(buttons[index]->r.h == container.h);
		assert(buttons[index]->r.y ==
		       container.y + (int)index *
		       (container.h + get_sector_btn_spacing()));
		assert(buttons[index]->r.x >= 0);
		assert(buttons[index]->r.x + buttons[index]->r.w <= logical_width);
		if (buttons[index]->r.w > maximum_width) {
			maximum_width = buttons[index]->r.w;
		}
		if (index > 0) {
			assert(buttons[index - 1]->r.y +
			       buttons[index - 1]->r.h <= buttons[index]->r.y);
			if (buttons[index]->r.w != buttons[0]->r.w) {
				widths_differ = true;
			}
		}
	}
	assert(widths_differ);

	int right_space = logical_width - first_x - maximum_width;
	assert(abs(first_x - right_space) <= 1);

	SDL_Rect title = sc_get_selection_title_bounds(heading);
	SDL_Rect separator = get_sector_separator(heading);
	assert(separator.x == title.x);
	assert(separator.w == title.w);
	assert(separator.h == SMALL_SEPARATOR_H);
	assert(separator.y == container.y + container.h +
	       get_sector_btn_spacing() / 2);

	SDL_Rect upper = get_upper_separator(heading);
	assert(upper.x == logical_width / 8);
	assert(upper.w == logical_width * 3 / 4);
	assert(upper.h == BIG_SEPARATOR_H);
	assert(upper.y == title.y + title.h + (int)SECTOR_TITLE_SEPARATOR);
}

static void assert_labels(const char *const names[5])
{
	for (size_t index = 0; index < 5; index++) {
		char expected[512];
		int length = snprintf(expected, sizeof(expected), "[%02zu] %s",
		                      index, names[index]);
		assert(length >= 0 && (size_t)length < sizeof(expected));
		assert(strcmp(rendered_labels[index], expected) == 0);
	}

	int reference_width = 0;
	for (unsigned int index = 0; index < 5; index++) {
		char prefix[8];
		int length = snprintf(prefix, sizeof(prefix), "[%02u] ", index);
		assert(length == 5);
		int width = 0;
		int height = 0;
		assert(TTF_SizeUTF8(g_font, prefix, &width, &height) == 0);
		assert(width > 0 && height > 0);
		if (index == 0) {
			reference_width = width;
		} else {
			assert(width == reference_width);
		}
	}
}

static void inject_mouse_release(int x, int y)
{
	ms_reset_mouse_values();
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONUP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_RELEASED;
	event.button.x = x;
	event.button.y = y;
	ms_mouse_button_handler(event);
}

static void assert_hit_rectangles(btn_t *const buttons[5])
{
	inject_mouse_release(buttons[0]->r.x + 1, buttons[0]->r.y + 1);
	assert(bt_chk_rel_btn(buttons[0], NULL));
	inject_mouse_release(buttons[0]->r.x, buttons[0]->r.y + 1);
	assert(!bt_chk_rel_btn(buttons[0], NULL));

	for (size_t index = 0; index < 5; index++) {
		int x = buttons[index]->r.x + buttons[index]->r.w - 1;
		int y = buttons[index]->r.y + 1;
		inject_mouse_release(x, y);
		assert(bt_chk_rel_btn(buttons[index], NULL) ==
		       buttons[index]->enabled);
	}

	size_t shortest = 0;
	int maximum_width = 0;
	for (size_t index = 0; index < 5; index++) {
		if (buttons[index]->r.w < buttons[shortest]->r.w) shortest = index;
		if (buttons[index]->r.w > maximum_width) {
			maximum_width = buttons[index]->r.w;
		}
	}
	assert(buttons[shortest]->r.w + 1 < maximum_width);
	inject_mouse_release(buttons[shortest]->r.x +
	                     buttons[shortest]->r.w + 1,
	                     buttons[shortest]->r.y + 1);
	assert(!bt_chk_rel_btn(buttons[shortest], NULL));
}

static void save_button_states(btn_t *const buttons[5],
	                           button_state_t states[5])
{
	for (size_t index = 0; index < 5; index++) {
		states[index] = (button_state_t){
			.enabled = buttons[index]->enabled,
			.hovered = buttons[index]->hovered,
			.animated = buttons[index]->animated,
			.anim_dir = buttons[index]->anim_dir,
			.anim_state = buttons[index]->anim_state,
			.rect = buttons[index]->rect
		};
	}
}

static void assert_button_states(btn_t *const buttons[5],
	                             const button_state_t states[5])
{
	for (size_t index = 0; index < 5; index++) {
		assert(buttons[index]->enabled == states[index].enabled);
		assert(buttons[index]->hovered == states[index].hovered);
		assert(buttons[index]->animated == states[index].animated);
		assert(buttons[index]->anim_dir == states[index].anim_dir);
		assert(buttons[index]->anim_state == states[index].anim_state);
		assert(buttons[index]->rect == states[index].rect);
	}
}

static void assert_unchanged_after_failure(
	btn_t *const buttons[5], btn_t *const previous[5],
	const SDL_Rect previous_rects[5],
	const button_state_t previous_states[5],
	const sc_typewriter_t *title, texture_t *previous_title_texture,
	size_t previous_type_index, size_t previous_character_count,
	Uint64 previous_time)
{
	for (size_t index = 0; index < 5; index++) {
		assert(buttons[index] == previous[index]);
		assert(memcmp(&buttons[index]->r, &previous_rects[index],
		              sizeof(previous_rects[index])) == 0);
	}
	assert_button_states(buttons, previous_states);
	assert(title->texture == previous_title_texture);
	assert(title->type_index == previous_type_index);
	assert(title->character_count == previous_character_count);
	assert(title->last_type_ms == previous_time);
	assert(title->done);
}

static void test_sector_list(void)
{
	static const char *const english_names[5] = {
		"ARCHITECTURE PRIMER", "JUMP FLOW UNIT", "COMPUTATION CORE",
		"BRANCHING ENGINE", "ADVANCED MODULE"
	};
	static const char *const spanish_names[5] = {
		"INTRODUCCIÓN A LA ARQUITECTURA", "UNIDAD DE FLUJO DE SALTOS",
		"NÚCLEO DE CÓMPUTO", "MOTOR DE BIFURCACIONES", "MÓDULO AVANZADO"
	};

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	bool levels[LV_LEVEL_QUANTITY] = {false};
	levels[LV_SECTOR_1_START] = true;
	levels[LV_SECTOR_3_START] = true;
	btn_t *buttons[5] = {0};

	reset_test_doubles();
	assert(create_sector_btns(buttons, levels, NULL,
	                          heading_for_language(L10N_ENGLISH),
	                          L10N_ENGLISH));
	assert(button_creation_order_valid);
	assert(texture_calls == 5 && measurement_calls == 5 && button_calls == 5);
	assert_labels(english_names);
	assert_list_layout(buttons, heading_for_language(L10N_ENGLISH));
	assert(buttons[0]->enabled);
	assert(buttons[1]->enabled);
	assert(!buttons[2]->enabled);
	assert(buttons[3]->enabled);
	assert(!buttons[4]->enabled);
	assert_hit_rectangles(buttons);

	for (size_t index = 0; index < 5; index++) {
		buttons[index]->hovered = index == 2;
		buttons[index]->animated = (index % 2) != 0;
		buttons[index]->anim_dir = index == 3;
		buttons[index]->anim_state = (int)index + 7;
		buttons[index]->rect = index == 4;
	}

	SDL_Rect english_rects[5];
	btn_t *english_buttons[5];
	button_state_t states[5];
	for (size_t index = 0; index < 5; index++) {
		english_rects[index] = buttons[index]->r;
		english_buttons[index] = buttons[index];
	}
	save_button_states(buttons, states);

	sc_typewriter_t title = {
		.last_type_ms = 1234,
		.type_index = strlen("SELECT SECTOR"),
		.character_count = strlen("SELECT SECTOR"),
		.done = true,
		.texture = dw_create_text_tex("SELECT SECTOR", C_SILVERGREY)
	};
	assert(title.texture != NULL);
	texture_t *english_title_texture = title.texture;

	reset_test_doubles();
	fail_texture_call = 2;
	assert(!refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_SPANISH),
		L10N_SPANISH));
	assert_unchanged_after_failure(buttons, english_buttons, english_rects,
	                               states, &title, english_title_texture,
	                               strlen("SELECT SECTOR"),
	                               strlen("SELECT SECTOR"), 1234);

	reset_test_doubles();
	fail_measurement_call = 2;
	assert(!refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_SPANISH),
		L10N_SPANISH));
	assert_unchanged_after_failure(buttons, english_buttons, english_rects,
	                               states, &title, english_title_texture,
	                               strlen("SELECT SECTOR"),
	                               strlen("SELECT SECTOR"), 1234);

	reset_test_doubles();
	fail_button_call = 2;
	assert(!refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_SPANISH),
		L10N_SPANISH));
	assert(button_creation_order_valid);
	assert_unchanged_after_failure(buttons, english_buttons, english_rects,
	                               states, &title, english_title_texture,
	                               strlen("SELECT SECTOR"),
	                               strlen("SELECT SECTOR"), 1234);

	char long_name[508];
	memset(long_name, 'X', sizeof(long_name));
	fixture_t long_english = modify_catalog(
		"data/locales/en.cfg", "screen.sector.name.architecture",
		long_name, sizeof(long_name));
	l10n_shutdown();
	assert(l10n_init(long_english.path, "data/locales/es.cfg") == L10N_OK);
	reset_test_doubles();
	assert(!refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_ENGLISH),
		L10N_ENGLISH));
	assert_unchanged_after_failure(buttons, english_buttons, english_rects,
	                               states, &title, english_title_texture,
	                               strlen("SELECT SECTOR"),
	                               strlen("SELECT SECTOR"), 1234);
	assert(texture_calls == 0 && button_calls == 0);
	l10n_shutdown();
	discard_catalog(&long_english);

	fixture_t missing_spanish = modify_catalog(
		"data/locales/es.cfg", "screen.sector.name.jump_flow", NULL, 0);
	assert(l10n_init("data/locales/en.cfg", missing_spanish.path) == L10N_OK);
	reset_test_doubles();
	assert(!refresh_sector_assets(
		buttons, levels, &title, "SELECCIONAR SECTOR", L10N_SPANISH));
	assert(texture_calls == 1 && button_calls == 0);
	assert_unchanged_after_failure(buttons, english_buttons, english_rects,
	                               states, &title, english_title_texture,
	                               strlen("SELECT SECTOR"),
	                               strlen("SELECT SECTOR"), 1234);
	l10n_shutdown();
	discard_catalog(&missing_spanish);

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	reset_test_doubles();
	assert(refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_SPANISH),
		L10N_SPANISH));
	assert(button_creation_order_valid);
	assert_labels(spanish_names);
	assert_list_layout(buttons, heading_for_language(L10N_SPANISH));
	assert_button_states(buttons, states);
	assert_hit_rectangles(buttons);
	assert(title.done && title.last_type_ms == 1234);

	int english_maximum = 0;
	int spanish_maximum = 0;
	for (size_t index = 0; index < 5; index++) {
		if (english_rects[index].w > english_maximum) {
			english_maximum = english_rects[index].w;
		}
		if (buttons[index]->r.w > spanish_maximum) {
			spanish_maximum = buttons[index]->r.w;
		}
	}
	assert(spanish_maximum > english_maximum);
	assert(buttons[0]->r.x != english_rects[0].x);

	reset_test_doubles();
	assert(refresh_sector_assets(
		buttons, levels, &title, heading_for_language(L10N_ENGLISH),
		L10N_ENGLISH));
	assert_labels(english_names);
	assert_list_layout(buttons, heading_for_language(L10N_ENGLISH));
	assert_button_states(buttons, states);
	for (size_t index = 0; index < 5; index++) {
		assert(memcmp(&buttons[index]->r, &english_rects[index],
		              sizeof(english_rects[index])) == 0);
	}

	int scaled_width = (int)((float)buttons[0]->r.w *
	                         (1.0f + bt_get_hover_factor() * 2.0f));
	SDL_Rect scaled = ax_scale_rect_percentage(
		buttons[0]->r, bt_get_hover_factor());
	assert(abs((2 * scaled.x + scaled.w) -
	           (2 * buttons[0]->r.x + buttons[0]->r.w)) <= 1);
	assert(scaled.w == scaled_width);

	destroy_sector_btns(buttons);
	sc_typewriter_free(&title);
	l10n_shutdown();
}

int main(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
		0, dm_get_logical_width(), dm_get_logical_height(), 32,
		SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);

	test_geometry_helper();
	test_sector_list();

	TTF_CloseFont(g_font);
	g_font = NULL;
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(g_screen);
	g_screen = NULL;
	TTF_Quit();
	SDL_Quit();
	puts("Sector-selection layout tests passed");
	return 0;
}
