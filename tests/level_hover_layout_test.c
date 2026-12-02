#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include <SDL_ttf.h>

#include "sdl_config.h"
#include "ui/button_bt.h"
#include "test_production_font.h"
#include "../source/ui/screens/select_level_sl.c"

extern iface_btn_t *ret_btn;

static const int SHIPPED_HOVER_MESSAGE_COUNT = 17;

static void assert_rect_inside_logical_canvas(SDL_Rect rect)
{
	assert(rect.w > 0 && rect.h > 0);
	assert(rect.x >= 0 && rect.y >= 0);
	assert((int64_t)rect.x + rect.w <= dm_get_logical_width());
	assert((int64_t)rect.y + rect.h <= dm_get_logical_height());
}

static void assert_rectangles_disjoint(SDL_Rect first, SDL_Rect second)
{
	assert((int64_t)first.x + first.w <= second.x ||
	       (int64_t)second.x + second.w <= first.x ||
	       (int64_t)first.y + first.h <= second.y ||
	       (int64_t)second.y + second.h <= first.y);
}

static void assert_no_return_control_overlap(SDL_Rect bounds)
{
	assert(ret_btn == NULL);
	iface_btn_t return_button = {0};
	ret_btn = &return_button;
	sb_handle_screen_resize();
	assert_rectangles_disjoint(bounds, return_button.r);
	ret_btn = NULL;
}

static void assert_rect_equal(SDL_Rect actual, SDL_Rect expected)
{
	assert(actual.x == expected.x);
	assert(actual.y == expected.y);
	assert(actual.w == expected.w);
	assert(actual.h == expected.h);
}

static void assert_message_complete(int level_id, SDL_Rect bounds,
	                                const char *expected)
{
	tx_styled_text_t *styled = tx_get_message_texture(level_id);
	assert(styled != NULL);
	assert(styled->row_count > 0);
	char reconstructed[512] = {0};
	size_t written = 0;
	for (int row = 0; row < styled->row_count; row++) {
		assert(styled->rows[row].rendered_width <= bounds.w);
		assert(styled->rows[row].test_text != NULL);
		size_t row_length = strlen(styled->rows[row].test_text);
		assert(row_length < sizeof(reconstructed) - written);
		memcpy(reconstructed + written, styled->rows[row].test_text,
		       row_length);
		written += row_length;
	}
	reconstructed[written] = '\0';
	assert(strcmp(reconstructed, expected) == 0);
}

static SDL_Rect assert_level_selection_layout(l10n_language_t language,
	                                         unsigned int sector_id)
{
	char screen_heading[128];
	char sector_heading[128];
	const char *sector_name = NULL;
	assert(build_level_screen_text(language, sector_id, screen_heading,
	                               sizeof(screen_heading), sector_heading,
	                               sizeof(sector_heading), &sector_name));
	assert(sector_name != NULL);

	SDL_Rect title = sc_get_selection_title_bounds(sector_heading);
	SDL_Rect subtitle = get_sector_subtitle_box(screen_heading, sector_name);
	SDL_Rect upper_separator = get_subtitle_separator(screen_heading);
	SDL_Rect first_button = get_level_button_box(screen_heading);
	SDL_Rect second_button = first_button;
	second_button.y += get_sel_level_offset_y();
	SDL_Rect lower_separator = get_sector_0_lower_separator(screen_heading);
	SDL_Rect hover_bounds;

	assert(get_level_hover_description_bounds(&hover_bounds, screen_heading));
	assert_rect_inside_logical_canvas(title);
	assert_rect_inside_logical_canvas(subtitle);
	assert_rect_inside_logical_canvas(upper_separator);
	assert_rect_inside_logical_canvas(first_button);
	assert_rect_inside_logical_canvas(second_button);
	assert_rect_inside_logical_canvas(lower_separator);
	assert_rect_inside_logical_canvas(hover_bounds);

	assert_rectangles_disjoint(title, subtitle);
	assert_rectangles_disjoint(subtitle, upper_separator);
	assert_rectangles_disjoint(upper_separator, first_button);
	assert_rectangles_disjoint(first_button, second_button);
	assert_rectangles_disjoint(second_button, lower_separator);
	assert_rectangles_disjoint(lower_separator, hover_bounds);
	assert_no_return_control_overlap(hover_bounds);
	assert(hover_bounds.y >= lower_separator.y + lower_separator.h +
	       (int)SECTOR_TITLE_SEPARATOR);

	return hover_bounds;
}

static int test_canonical_hover_messages(void)
{
	char screen_heading[128];
	char sector_heading[128];
	const char *sector_name = NULL;
	assert(build_level_screen_text(L10N_ENGLISH, 0, screen_heading,
	                               sizeof(screen_heading), sector_heading,
	                               sizeof(sector_heading), &sector_name));
	SDL_Rect bounds =
	    assert_level_selection_layout(L10N_ENGLISH, 0);
	int text_height = sc_get_selection_description_text_height();
	assert(bounds.h / text_height >= 1);

	tx_styled_text_options_t options = {
		.highlight_arch_tokens = false,
		.parse_authoring_prefixes = false,
		.body_color = C_GREY
	};
	tx_styled_text_t *short_message = tx_create_styled_text_for_width(
	    bounds.w, text_height, "ARCHITECTURE INTRODUCTION", &options);
	assert(short_message != NULL);
	assert(short_message->row_count == 1);
	assert(short_message->rows[0].rendered_width <= bounds.w);
	tx_free_styled_text(short_message);

	const int sector_starts[] = {0, LV_SECTOR_1_START, LV_SECTOR_2_START};
	int maximum_row_count = 0;
	for (size_t sector = 0;
	     sector < sizeof(sector_starts) / sizeof(sector_starts[0]); sector++) {
		int first_level_id = sector_starts[sector];
		load_sector_hover_messages(first_level_id, screen_heading);
		int end_level_id = first_level_id + LV_SECTOR_LV_QTY;
		if (end_level_id > SHIPPED_HOVER_MESSAGE_COUNT)
			end_level_id = SHIPPED_HOVER_MESSAGE_COUNT;
		for (int level_id = first_level_id; level_id < end_level_id; level_id++) {
			char expected[512];
			assert(lc_load_hover_message(level_id, expected, sizeof(expected)) ==
			       SUCCESS);
			assert_message_complete(level_id, bounds, expected);
			tx_styled_text_t *styled = tx_get_message_texture(level_id);
			assert(styled != NULL);
			assert(styled->row_count <= bounds.h / text_height);
			if (styled->row_count > maximum_row_count)
				maximum_row_count = styled->row_count;
		}
	}
	assert(maximum_row_count > 1);
	assert(bounds.h / text_height >= maximum_row_count);

	tx_styled_text_t *draw_message =
	    tx_get_message_texture(LV_SECTOR_2_START);
	assert(draw_message != NULL);
	assert(SDL_RenderSetClipRect(g_renderer, NULL) == 0);
	tx_draw_styled_text(bounds, text_height, draw_message, 0);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_FALSE);

	SDL_Rect prior_clip = {
		.x = bounds.x + 5,
		.y = bounds.y + 5,
		.w = bounds.w / 2,
		.h = bounds.h / 2
	};
	assert(SDL_RenderSetClipRect(g_renderer, &prior_clip) == 0);
	tx_draw_styled_text(bounds, text_height, draw_message, 0);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_TRUE);
	SDL_Rect restored_clip;
	SDL_RenderGetClipRect(g_renderer, &restored_clip);
	assert_rect_equal(restored_clip, prior_clip);
	assert(SDL_RenderSetClipRect(g_renderer, NULL) == 0);
	tx_free_level_text_textures();
	printf("%dx%d hover bounds: x=%d y=%d w=%d h=%d; max rows=%d\n",
	       dm_get_logical_width(), dm_get_logical_height(), bounds.x, bounds.y,
	       bounds.w, bounds.h, maximum_row_count);
	return maximum_row_count;
}

static void test_localized_hover_bounds(void)
{
	char english_heading[128];
	char english_sector_heading[128];
	char spanish_heading[128];
	char spanish_sector_heading[128];
	const char *english_sector_name = NULL;
	const char *spanish_sector_name = NULL;
	assert(build_level_screen_text(L10N_ENGLISH, 0, english_heading,
	                               sizeof(english_heading),
	                               english_sector_heading,
	                               sizeof(english_sector_heading),
	                               &english_sector_name));
	assert(build_level_screen_text(L10N_SPANISH, 0, spanish_heading,
	                               sizeof(spanish_heading),
	                               spanish_sector_heading,
	                               sizeof(spanish_sector_heading),
	                               &spanish_sector_name));
	assert(strcmp(english_heading, spanish_heading) != 0);
	assert(strcmp(english_sector_name, spanish_sector_name) != 0);

	const l10n_language_t languages[] = {L10N_ENGLISH, L10N_SPANISH};
	const unsigned int sectors[] = {0, 1};
	for (size_t language = 0;
	     language < sizeof(languages) / sizeof(languages[0]); language++) {
		for (size_t sector = 0;
		     sector < sizeof(sectors) / sizeof(sectors[0]); sector++) {
			SDL_Rect bounds = assert_level_selection_layout(
			    languages[language], sectors[sector]);
			assert(bounds.h >= sc_get_selection_description_text_height());
		}
	}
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

	assert(dm_get_logical_width() == DM_LOGICAL_CANVAS_WIDTH);
	assert(dm_get_logical_height() == DM_LOGICAL_CANVAS_HEIGHT);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	test_localized_hover_bounds();
	int maximum_rows = test_canonical_hover_messages();
	assert(maximum_rows <= DM_LOGICAL_CANVAS_HEIGHT /
	       sc_get_selection_description_text_height());
	l10n_shutdown();

	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("level hover layout tests passed");
	return 0;
}
