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

#include "draw_dw.h"
#include "dimensions_dm.h"
#include "localization_l10n.h"
#include "sdl_config.h"
#include "test_production_font.h"
#include "ui/button_bt.h"
#include "ui/reset_menu_rm.h"
#include "utf8_u8.h"

typedef struct texture_record_t {
	texture_t *texture;
	char text[128];
	bool alive;
} texture_record_t;

typedef struct array_record_t {
	texture_array_t *array;
	char text[256];
	bool alive;
} array_record_t;

enum {
	TEXTURE_RECORD_CAPACITY = 256,
	ARRAY_RECORD_CAPACITY = 32
};

static texture_record_t texture_records[TEXTURE_RECORD_CAPACITY];
static size_t texture_record_count;
static array_record_t array_records[ARRAY_RECORD_CAPACITY];
static size_t array_record_count;
static int construction_call_count;
static int fail_construction_at = -1;
static int button_call_count;
static int fail_button_at = -1;
static size_t live_button_count;
static size_t draw_button_count;
static iface_btn_t *released_button;
static size_t release_sound_count;
static size_t log_count;

static texture_t *test_create_text_texture(const char *text, SDL_Color color);
static texture_array_t *test_create_wrapped_text(
	int width, int height, SDL_Color color, const char *text);
static void test_free_texture(texture_t *texture);
static void test_free_texture_array(texture_array_t *array);
static iface_btn_t *test_create_iface_button(
	SDL_Rect rect, texture_t *texture, bool enabled);
static void test_destroy_iface_button(iface_btn_t *button);
static bool test_button_released(iface_btn_t *button, Mix_Chunk *sound);
static int test_draw_iface_button(
	iface_btn_t *button, bool blocked, Mix_Chunk *hover_sound);
static void test_draw_iface_box(SDL_Rect rect, texture_t *heading);
static void test_draw_wrapped_text(
	SDL_Rect rect, int height, texture_array_t *array);
static void test_log_output(void *userdata, int category,
	SDL_LogPriority priority, const char *message);

#define dw_create_text_tex test_create_text_texture
#define dw_create_text_tex_array_by_h test_create_wrapped_text
#define dw_free_texture test_free_texture
#define dw_free_texture_array test_free_texture_array
#define bt_create_iface_btn test_create_iface_button
#define bt_destroy_iface_btn test_destroy_iface_button
#define bt_chk_rel_iface_btn test_button_released
#define bt_draw_iface_btn test_draw_iface_button
#define dw_draw_iface_box test_draw_iface_box
#define dw_draw_wrapped_texture_by_h test_draw_wrapped_text
#include "../source/ui/rest_menu_rm.c"
#undef dw_draw_wrapped_texture_by_h
#undef dw_draw_iface_box
#undef bt_draw_iface_btn
#undef bt_chk_rel_iface_btn
#undef bt_destroy_iface_btn
#undef bt_create_iface_btn
#undef dw_free_texture_array
#undef dw_free_texture
#undef dw_create_text_tex_array_by_h
#undef dw_create_text_tex

static texture_record_t *find_texture_record(const texture_t *texture)
{
	for (size_t index = texture_record_count; index > 0; index--) {
		texture_record_t *record = &texture_records[index - 1];
		if (record->texture == texture && record->alive) {
			return record;
		}
	}
	return NULL;
}

static texture_t *test_create_text_texture(const char *text, SDL_Color color)
{
	int call = construction_call_count++;
	if (call == fail_construction_at) {
		return NULL;
	}
	assert(text != NULL && strlen(text) < sizeof(texture_records[0].text));
	texture_t *texture = dw_create_text_tex(text, color);
	if (texture == NULL) {
		return NULL;
	}
	assert(texture_record_count < TEXTURE_RECORD_CAPACITY);
	texture_records[texture_record_count++] = (texture_record_t){
		.texture = texture,
		.alive = true
	};
	strcpy(texture_records[texture_record_count - 1].text, text);
	return texture;
}

static texture_array_t *test_create_wrapped_text(
	int width, int height, SDL_Color color, const char *text)
{
	int call = construction_call_count++;
	if (call == fail_construction_at) {
		return NULL;
	}
	assert(text != NULL && strlen(text) < sizeof(array_records[0].text));
	texture_array_t *array =
		dw_create_text_tex_array_by_h(width, height, color, text);
	if (array == NULL) {
		return NULL;
	}
	assert(array_record_count < ARRAY_RECORD_CAPACITY);
	array_records[array_record_count++] = (array_record_t){
		.array = array,
		.alive = true
	};
	strcpy(array_records[array_record_count - 1].text, text);
	return array;
}

static void test_free_texture(texture_t *texture)
{
	if (texture == NULL) {
		return;
	}
	texture_record_t *record = find_texture_record(texture);
	assert(record != NULL && record->alive);
	record->alive = false;
	dw_free_texture(texture);
}

static array_record_t *find_array_record(const texture_array_t *array)
{
	for (size_t index = array_record_count; index > 0; index--) {
		array_record_t *record = &array_records[index - 1];
		if (record->array == array && record->alive) {
			return record;
		}
	}
	return NULL;
}

static void test_free_texture_array(texture_array_t *array)
{
	if (array == NULL) {
		return;
	}
	array_record_t *record = find_array_record(array);
	assert(record != NULL && record->alive);
	record->alive = false;
	dw_free_texture_array(array);
}

static iface_btn_t *test_create_iface_button(
	SDL_Rect rect, texture_t *texture, bool enabled)
{
	if (button_call_count++ == fail_button_at) {
		return NULL;
	}
	iface_btn_t *button = bt_create_iface_btn(rect, texture, enabled);
	if (button != NULL) {
		live_button_count++;
	}
	return button;
}

static void test_destroy_iface_button(iface_btn_t *button)
{
	assert(button != NULL && live_button_count > 0);
	texture_record_t *record = find_texture_record(button->t);
	assert(record != NULL && record->alive);
	record->alive = false;
	live_button_count--;
	bt_destroy_iface_btn(button);
}

static bool test_button_released(iface_btn_t *button, Mix_Chunk *sound)
{
	if (released_button != button || !button->enabled) {
		return false;
	}
	assert(sound == g_sfx_iface_back_cancel);
	released_button = NULL;
	release_sound_count++;
	return true;
}

static int test_draw_iface_button(
	iface_btn_t *button, bool blocked, Mix_Chunk *hover_sound)
{
	(void)blocked;
	(void)hover_sound;
	assert(button != NULL);
	draw_button_count++;
	return 0;
}

static void test_draw_iface_box(SDL_Rect rect, texture_t *heading)
{
	(void)rect;
	assert(heading != NULL);
}

static void test_draw_wrapped_text(
	SDL_Rect rect, int height, texture_array_t *array)
{
	assert(rect.w > 0 && rect.h > 0 && height == ty_message_height());
	assert(array != NULL && array->size > 0);
}

static void test_log_output(void *userdata, int category,
	SDL_LogPriority priority, const char *message)
{
	(void)userdata;
	(void)category;
	(void)priority;
	(void)message;
	log_count++;
}

static size_t live_texture_count(void)
{
	size_t count = 0;
	for (size_t index = 0; index < texture_record_count; index++) {
		if (texture_records[index].alive) {
			count++;
		}
	}
	return count;
}

static size_t live_array_count(void)
{
	size_t count = 0;
	for (size_t index = 0; index < array_record_count; index++) {
		if (array_records[index].alive) {
			count++;
		}
	}
	return count;
}

static const char *texture_text(const texture_t *texture)
{
	texture_record_t *record = find_texture_record(texture);
	assert(record != NULL && record->alive);
	return record->text;
}

static const char *array_text(const texture_array_t *array)
{
	array_record_t *record = find_array_record(array);
	assert(record != NULL && record->alive);
	return record->text;
}

static const char *localized_text(l10n_language_t language, l10n_key_t key)
{
	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	assert(result.status == L10N_OK || result.status == L10N_FALLBACK);
	assert(result.text != NULL);
	return result.text;
}

static void assert_no_assets(void)
{
	assert(!g_reset_menu.initialized);
	assert(!g_reset_menu.visible);
	assert(g_reset_menu.assets.heading == NULL);
	assert(g_reset_menu.assets.question == NULL);
	assert(g_reset_menu.assets.no_button == NULL);
	assert(g_reset_menu.assets.yes_button == NULL);
	assert(g_reset_menu.asset_revision == 0);
	assert(g_reset_menu.failed_revision == 0);
	assert(live_texture_count() == 0);
	assert(live_array_count() == 0);
	assert(live_button_count == 0);
}

static void assert_dialog_text(l10n_language_t language)
{
	assert(strcmp(texture_text(g_reset_menu.assets.heading),
	              localized_text(language, L10N_KEY_DIALOG_RESET_HEADING)) == 0);
	assert(strcmp(array_text(g_reset_menu.assets.question),
	              localized_text(language, L10N_KEY_DIALOG_RESET_QUESTION)) == 0);
	assert(strcmp(texture_text(g_reset_menu.assets.no_button->t),
	              localized_text(language, L10N_KEY_COMMON_NO)) == 0);
	assert(strcmp(texture_text(g_reset_menu.assets.yes_button->t),
	              localized_text(language, L10N_KEY_COMMON_YES)) == 0);
}

static bool rect_inside(SDL_Rect inner, SDL_Rect outer)
{
	return inner.x >= outer.x && inner.y >= outer.y &&
	       inner.x + inner.w <= outer.x + outer.w &&
	       inner.y + inner.h <= outer.y + outer.h;
}

static void assert_dialog_geometry(void)
{
	SDL_Rect dialog = dw_get_iface_big_center_box();
	SDL_Rect content = dw_get_iface_content_box(dialog);
	SDL_Rect header = dw_get_iface_header_box(dialog);
	SDL_Rect no_rect = g_reset_menu.assets.no_button->r;
	SDL_Rect yes_rect = g_reset_menu.assets.yes_button->r;
	int question_height = ty_message_height();
	SDL_Rect question_box = content;
	question_box.h -= no_rect.h;
	int used_height = g_reset_menu.assets.question->size * question_height;
	int question_y = question_box.y + (question_box.h - used_height) / 2;

	assert(dialog.w == 420 && dialog.h == 330);
	assert(dialog.x == (dm_get_logical_width() - dialog.w) / 2);
	assert(dialog.y == (dm_get_logical_height() - dialog.h) / 2);
	assert(rect_inside(dialog, (SDL_Rect){
		.x = 0, .y = 0,
		.w = dm_get_logical_width(), .h = dm_get_logical_height()
	}));
	assert(rect_inside(no_rect, content));
	assert(rect_inside(yes_rect, content));
	assert(no_rect.x + no_rect.w <= yes_rect.x);
	assert(no_rect.y == yes_rect.y);
	assert(used_height <= question_box.h);
	assert(question_y + used_height <= no_rect.y);

	texture_t *heading = g_reset_menu.assets.heading;
	assert(heading->w > 0 && heading->h > 0);
	assert((int64_t)heading->w * dw_get_h_iface_header_txt() /
	       heading->h <= header.w);
	for (int index = 0; index < g_reset_menu.assets.question->size; index++) {
		texture_t *line = g_reset_menu.assets.question->t[index];
		if (line != NULL) {
			assert(line->w > 0 && line->h > 0);
			assert((int64_t)line->w * question_height / line->h <= content.w);
		}
	}
	assert((int64_t)g_reset_menu.assets.no_button->t->w * 30 /
	       g_reset_menu.assets.no_button->t->h <= no_rect.w);
	assert((int64_t)g_reset_menu.assets.yes_button->t->w * 30 /
	       g_reset_menu.assets.yes_button->t->h <= yes_rect.w);
}

static void assert_no_orphan_assets(void)
{
	assert(live_texture_count() == 3);
	assert(live_array_count() == 1);
	assert(live_button_count == 2);
	assert(g_reset_menu.assets.heading != NULL);
	assert(g_reset_menu.assets.question != NULL);
	assert(g_reset_menu.assets.no_button != NULL);
	assert(g_reset_menu.assets.yes_button != NULL);
}

static void test_initialization_and_construction_failures(void)
{
	rm_destroy_rst_menu();
	assert_no_assets();
	assert(!rm_init_rst_menu());

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	for (int failure = 0; failure < 4; failure++) {
		construction_call_count = 0;
		fail_construction_at = failure;
		assert(!rm_init_rst_menu());
		fail_construction_at = -1;
		assert_no_assets();
		rm_destroy_rst_menu();
		assert_no_assets();
	}
	for (int failure = 0; failure < 2; failure++) {
		button_call_count = 0;
		fail_button_at = failure;
		assert(!rm_init_rst_menu());
		fail_button_at = -1;
		assert_no_assets();
	}

	assert(rm_init_rst_menu());
	assert(g_reset_menu.initialized);
	assert(g_reset_menu.asset_revision == l10n_revision());
	assert_dialog_text(L10N_ENGLISH);
	assert_dialog_geometry();
	assert_no_orphan_assets();
}

static void test_revision_refresh_and_state_preservation(void)
{
	SDL_Rect dialog = dw_get_iface_big_center_box();
	size_t calls_before = (size_t)construction_call_count;
	uint64_t revision_before = l10n_revision();
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == revision_before);
	assert(rm_init_rst_menu());
	assert((size_t)construction_call_count == calls_before);

	rm_set_rst_menu(true);
	g_reset_menu.assets.no_button->hovered = true;
	g_reset_menu.assets.yes_button->enabled = false;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	released_button = NULL;
	size_t releases_before = release_sound_count;
	rm_render_rst_menu(true);
	assert(rm_chk_rst_menu_state());
	assert(g_reset_menu.asset_revision == l10n_revision());
	assert_dialog_text(L10N_SPANISH);
	assert_dialog_geometry();
	assert(g_reset_menu.assets.no_button->hovered);
	assert(!g_reset_menu.assets.yes_button->enabled);
	assert(released_button == NULL && release_sound_count == releases_before);
	assert(draw_button_count == 2);
	SDL_Rect spanish_dialog = dw_get_iface_big_center_box();
	assert(spanish_dialog.x == dialog.x && spanish_dialog.y == dialog.y &&
	       spanish_dialog.w == dialog.w && spanish_dialog.h == dialog.h);

	rm_set_rst_menu(false);
	size_t hidden_calls = (size_t)construction_call_count;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert((size_t)construction_call_count == hidden_calls);
	rm_set_rst_menu(true);
	assert_dialog_text(L10N_ENGLISH);
	assert(g_reset_menu.asset_revision == l10n_revision());
	assert(g_reset_menu.assets.no_button->hovered);
	assert(!g_reset_menu.assets.yes_button->enabled);
	assert_dialog_geometry();

	g_reset_menu.assets.yes_button->enabled = true;
	calls_before = (size_t)construction_call_count;
	assert(rm_init_rst_menu());
	assert((size_t)construction_call_count == calls_before);
}

static void test_transactional_refresh_failures(void)
{
	rm_set_rst_menu(true);
	for (int failure = 0; failure < 4; failure++) {
		l10n_language_t language = failure % 2 == 0 ?
			L10N_SPANISH : L10N_ENGLISH;
		assert(l10n_set_language(language) == L10N_OK);
		rm_assets_t previous = g_reset_menu.assets;
		size_t logs_before = log_count;
		construction_call_count = 0;
		fail_construction_at = failure;
		rm_render_rst_menu(true);
		assert(g_reset_menu.assets.heading == previous.heading);
		assert(g_reset_menu.assets.question == previous.question);
		assert(g_reset_menu.assets.no_button == previous.no_button);
		assert(g_reset_menu.assets.yes_button == previous.yes_button);
		assert(g_reset_menu.asset_revision != l10n_revision());
		assert(g_reset_menu.failed_revision == l10n_revision());
		assert(rm_chk_rst_menu_state());
		assert_no_orphan_assets();
		assert_dialog_text(L10N_ENGLISH);
		assert(log_count == logs_before + 1);
		rm_render_rst_menu(true);
		assert(log_count == logs_before + 1);
	}
	fail_construction_at = -1;

	for (int failure = 0; failure < 2; failure++) {
		l10n_language_t language = failure == 0 ?
			L10N_SPANISH : L10N_ENGLISH;
		assert(l10n_set_language(language) == L10N_OK);
		rm_assets_t previous = g_reset_menu.assets;
		size_t logs_before = log_count;
		button_call_count = 0;
		fail_button_at = failure;
		rm_render_rst_menu(true);
		fail_button_at = -1;
		assert(g_reset_menu.assets.heading == previous.heading);
		assert(g_reset_menu.assets.question == previous.question);
		assert(g_reset_menu.assets.no_button == previous.no_button);
		assert(g_reset_menu.assets.yes_button == previous.yes_button);
		assert(g_reset_menu.asset_revision != l10n_revision());
		assert(g_reset_menu.failed_revision == l10n_revision());
		assert_no_orphan_assets();
		assert_dialog_text(L10N_ENGLISH);
		assert(log_count == logs_before + 1);
	}

	rm_set_rst_menu(false);
	rm_set_rst_menu(true);
	assert(g_reset_menu.asset_revision == l10n_revision());
	assert(g_reset_menu.failed_revision == 0);
	assert_dialog_text(L10N_ENGLISH);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	rm_render_rst_menu(true);
	assert(g_reset_menu.asset_revision == l10n_revision());
	assert(g_reset_menu.failed_revision == 0);
	assert_dialog_text(L10N_SPANISH);
	assert_no_orphan_assets();
}

static void test_cancel_confirm_and_teardown(void)
{
	size_t sounds_before = release_sound_count;
	released_button = g_reset_menu.assets.no_button;
	assert(!rm_chk_rst_menu_btns(true));
	assert(!rm_chk_rst_menu_state());
	assert(release_sound_count == sounds_before + 1);

	rm_set_rst_menu(true);
	released_button = g_reset_menu.assets.yes_button;
	assert(rm_chk_rst_menu_btns(true));
	assert(!rm_chk_rst_menu_state());
	assert(release_sound_count == sounds_before + 2);

	rm_destroy_rst_menu();
	assert_no_assets();
	rm_destroy_rst_menu();
	assert_no_assets();
	assert(rm_init_rst_menu());
	assert_dialog_text(L10N_SPANISH);
	rm_destroy_rst_menu();
	assert_no_assets();
}

static char *incomplete_spanish_catalog(void)
{
	char path[] = "/tmp/reset-menu-localization-XXXXXX";
	int descriptor = mkstemp(path);
	assert(descriptor >= 0);
	FILE *output = fdopen(descriptor, "wb");
	FILE *source = fopen("data/locales/es.cfg", "rb");
	assert(output != NULL && source != NULL);
	char line[1024];
	while (fgets(line, sizeof(line), source) != NULL) {
		if (strncmp(line, "dialog.reset.question =", 23) != 0) {
			assert(fputs(line, output) >= 0);
		}
	}
	assert(!ferror(source));
	assert(fclose(source) == 0);
	assert(fclose(output) == 0);
	return strdup(path);
}

static void test_missing_spanish_translation_falls_back(void)
{
	char *spanish_path = incomplete_spanish_catalog();
	rm_destroy_rst_menu();
	l10n_shutdown();
	assert(l10n_init("data/locales/en.cfg", spanish_path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(rm_init_rst_menu());
	assert(strcmp(texture_text(g_reset_menu.assets.heading),
	              "ALERTA DEL SISTEMA") == 0);
	assert(strcmp(array_text(g_reset_menu.assets.question),
	              "Do you want to restart the current level?") == 0);
	rm_destroy_rst_menu();
	assert_no_assets();
	l10n_shutdown();
	assert(unlink(spanish_path) == 0);
	free(spanish_path);
}

static void test_production_font_geometry(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(rm_init_rst_menu());
	SDL_Rect english_dialog = dw_get_iface_big_center_box();
	assert_dialog_geometry();
	assert(TTF_WasInit() != 0 && g_font != NULL);

	for (int language = L10N_ENGLISH; language <= L10N_SPANISH; language++) {
		const char *heading = localized_text(
			(l10n_language_t)language, L10N_KEY_DIALOG_RESET_HEADING);
		const char *question = localized_text(
			(l10n_language_t)language, L10N_KEY_DIALOG_RESET_QUESTION);
		int width = 0;
		int height = 0;
		assert(u8_is_valid(heading, strlen(heading)));
		assert(u8_is_valid(question, strlen(question)));
		assert(TTF_SizeUTF8(g_font, heading, &width, &height) == 0);
		assert(height > 0);
		SDL_Rect header_box = dw_get_iface_header_box(english_dialog);
		assert((int64_t)width * dw_get_h_iface_header_txt() / height <=
		       header_box.w);
		assert(TTF_SizeUTF8(g_font, question, &width, &height) == 0);
		assert(width > 0 && height > 0);
	}

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	rm_set_rst_menu(true);
	rm_render_rst_menu(true);
	assert_dialog_geometry();
	SDL_Rect spanish_dialog = dw_get_iface_big_center_box();
	assert(english_dialog.x == spanish_dialog.x &&
	       english_dialog.y == spanish_dialog.y &&
	       english_dialog.w == spanish_dialog.w &&
	       english_dialog.h == spanish_dialog.h);
	rm_destroy_rst_menu();
	l10n_shutdown();
}

int main(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
		0, 1920, 1080, 32, SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);
	SDL_LogSetOutputFunction(test_log_output, NULL);

	test_initialization_and_construction_failures();
	test_revision_refresh_and_state_preservation();
	test_transactional_refresh_failures();
	test_cancel_confirm_and_teardown();
	test_missing_spanish_translation_falls_back();
	test_production_font_geometry();
	assert_no_assets();

	TTF_CloseFont(g_font);
	g_font = NULL;
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(g_screen);
	g_screen = NULL;
	TTF_Quit();
	SDL_Quit();
	puts("Reset menu localization tests passed");
	return 0;
}
