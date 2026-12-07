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
#include "level_text_lt.h"
#include "utf8_u8.h"
#include "test_production_font.h"
#include "../source/ui/screens/select_level_sl.c"

extern iface_btn_t *ret_btn;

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

static void assert_message_fits(const tx_styled_text_t *styled,
	                            SDL_Rect bounds, const char *expected)
{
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
	assert(written > 0);
	assert(u8_is_valid(reconstructed, written));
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
	assert_rect_equal(hover_bounds, (SDL_Rect){.x = 360, .y = 863,
	                                           .w = 1200, .h = 201});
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

static int test_hover_messages_in_both_languages(void)
{
	char screen_heading[128];
	char sector_heading[128];
	const char *sector_name = NULL;
	assert(build_level_screen_text(L10N_ENGLISH, 0, screen_heading,
	                               sizeof(screen_heading), sector_heading,
	                               sizeof(sector_heading), &sector_name));
	SDL_Rect bounds = assert_level_selection_layout(L10N_ENGLISH, 0);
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
	tx_free_styled_text(short_message);

	const char *wrapped_text =
	    "This fixture deliberately contains enough ordinary words to wrap "
	    "across multiple rows in the level selection description area, "
	    "without depending on the wording of any level.";
	tx_styled_text_t *wrapped_message = tx_create_styled_text_for_width(
	    bounds.w, text_height, wrapped_text, &options);
	assert_message_fits(wrapped_message, bounds, wrapped_text);
	assert(wrapped_message->row_count > 1);
	assert(wrapped_message->row_count <= bounds.h / text_height);
	tx_free_styled_text(wrapped_message);

	const l10n_language_t languages[] = {L10N_ENGLISH, L10N_SPANISH};
	const unsigned int sectors[] = {0, 1};
	int maximum_rows[2] = {0};
	for (size_t language = 0;
	     language < sizeof(languages) / sizeof(languages[0]); language++) {
		for (size_t sector = 0;
		     sector < sizeof(sectors) / sizeof(sectors[0]); sector++) {
			char screen_heading[128];
			char sector_heading[128];
			const char *sector_name = NULL;
			unsigned int sector_id = sectors[sector];
			int first_level_id = (int)sector_id * LV_SECTOR_LV_QTY;
			assert(build_level_screen_text(
				languages[language], sector_id, screen_heading,
				sizeof(screen_heading), sector_heading,
				sizeof(sector_heading), &sector_name));
			SDL_Rect bounds =
				assert_level_selection_layout(languages[language], sector_id);
			level_hover_cache_t cache = {0};
			assert(build_level_hover_cache(
				first_level_id, languages[language], screen_heading, &cache));
			int text_height = sc_get_selection_description_text_height();
			assert(bounds.h / text_height >= 1);
			for (int index = 0; index < LV_SECTOR_LV_QTY; index++) {
				int level_id = first_level_id + index;
				lt_level_text_t text = {0};
				assert(lt_get(level_id, languages[language], &text));
				assert(text.hover_message != NULL &&
				       text.hover_message[0] != '\0');
				assert(u8_is_valid(text.hover_message,
				                   strlen(text.hover_message)));
				tx_styled_text_t *styled = cache.messages[index];
				assert_message_fits(styled, bounds, text.hover_message);
				assert(styled->row_count <= bounds.h / text_height);
				if (styled->row_count > maximum_rows[language]) {
					maximum_rows[language] = styled->row_count;
				}
			}
			destroy_level_hover_cache(&cache);
		}
	}
	assert(maximum_rows[L10N_ENGLISH] > 0);
	assert(maximum_rows[L10N_SPANISH] > 0);

	lt_level_text_t spanish_last_level = {0};
	assert(lt_get(LT_IMPLEMENTED_LEVEL_COUNT - 1, L10N_SPANISH,
	              &spanish_last_level));
	tx_styled_text_t *localized_message = tx_create_styled_text_for_width(
		bounds.w, text_height, spanish_last_level.hover_message, &options);
	assert(localized_message != NULL);
	assert(localized_message->row_count <= bounds.h / text_height);
	assert(SDL_RenderSetClipRect(g_renderer, NULL) == 0);
	tx_draw_styled_text(bounds, text_height, localized_message, 0);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_FALSE);

	SDL_Rect prior_clip = {
		.x = bounds.x + 5,
		.y = bounds.y + 5,
		.w = bounds.w / 2,
		.h = bounds.h / 2
	};
	assert(SDL_RenderSetClipRect(g_renderer, &prior_clip) == 0);
	tx_draw_styled_text(bounds, text_height, localized_message, 0);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_TRUE);
	SDL_Rect restored_clip;
	SDL_RenderGetClipRect(g_renderer, &restored_clip);
	assert_rect_equal(restored_clip, prior_clip);
	assert(SDL_RenderSetClipRect(g_renderer, NULL) == 0);
	tx_free_styled_text(localized_message);
	printf("%dx%d hover bounds: x=%d y=%d w=%d h=%d; max rows=%d\n",
	       dm_get_logical_width(), dm_get_logical_height(), bounds.x, bounds.y,
	       bounds.w, bounds.h, maximum_rows[L10N_ENGLISH]);
	printf("Spanish hover maximum rows=%d\n", maximum_rows[L10N_SPANISH]);
	return maximum_rows[L10N_ENGLISH];
}

static void test_hover_cache_refresh_preserves_state(void)
{
	char english_heading[128];
	char english_sector_heading[128];
	char spanish_heading[128];
	char spanish_sector_heading[128];
	const char *sector_name = NULL;
	assert(build_level_screen_text(L10N_ENGLISH, 0, english_heading,
	                               sizeof(english_heading),
	                               english_sector_heading,
	                               sizeof(english_sector_heading),
	                               &sector_name));
	level_hover_cache_t active = {0};
	level_hover_cache_t replacement = {0};
	assert(build_level_hover_cache(0, L10N_ENGLISH, english_heading, &active));

	level_hover_state_t hover_state = {
		.texture = active.messages[3],
		.changed_at_ms = 1234,
		.previous_button_index = 3
	};
	tx_styled_text_t *previous_message = hover_state.texture;
	assert(build_level_screen_text(L10N_SPANISH, 0, spanish_heading,
	                               sizeof(spanish_heading),
	                               spanish_sector_heading,
	                               sizeof(spanish_sector_heading),
	                               &sector_name));
	SDL_Rect bounds = assert_level_selection_layout(L10N_SPANISH, 0);
	assert(TTF_GlyphIsProvided32(g_font, 0x00da) != 0);
	assert(!build_level_hover_cache(
		LT_IMPLEMENTED_LEVEL_COUNT, L10N_SPANISH, spanish_heading,
		&replacement));
	assert(replacement.messages == NULL && replacement.count == 0);
	assert(active.messages[3] == previous_message);
	assert(hover_state.texture == previous_message);
	assert(hover_state.previous_button_index == 3);
	assert(hover_state.changed_at_ms == 1234);

	const l10n_language_t languages[] = {
		L10N_SPANISH, L10N_ENGLISH, L10N_SPANISH
	};
	for (size_t index = 0; index < sizeof(languages) / sizeof(languages[0]);
	     index++) {
		assert(l10n_set_language(languages[index]) == L10N_OK);
		const char *heading = languages[index] == L10N_SPANISH
		                          ? spanish_heading : english_heading;
		assert(build_level_hover_cache(0, l10n_current_language(), heading,
		                               &replacement));
		replace_level_hover_cache(&active, &replacement, &hover_state);
		assert(replacement.messages == NULL && replacement.count == 0);
		assert(hover_state.texture == active.messages[3]);
		assert(hover_state.previous_button_index == 3);
		assert(hover_state.changed_at_ms == 1234);
		lt_level_text_t selected = {0};
		assert(lt_get(3, languages[index], &selected));
		assert_message_fits(hover_state.texture, bounds, selected.hover_message);
		assert(hover_state.texture->row_count <=
		       bounds.h / sc_get_selection_description_text_height());
	}
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	destroy_level_hover_cache(&active);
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
	assert(english_heading[0] != '\0' && spanish_heading[0] != '\0');
	assert(english_sector_name != NULL && english_sector_name[0] != '\0');
	assert(spanish_sector_name != NULL && spanish_sector_name[0] != '\0');
	assert(u8_is_valid(english_heading, strlen(english_heading)));
	assert(u8_is_valid(spanish_heading, strlen(spanish_heading)));
	assert(u8_is_valid(english_sector_name, strlen(english_sector_name)));
	assert(u8_is_valid(spanish_sector_name, strlen(spanish_sector_name)));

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
	assert(lt_init("data/levels"));
	test_localized_hover_bounds();
	test_hover_cache_refresh_preserves_state();
	int maximum_rows = test_hover_messages_in_both_languages();
	assert(maximum_rows <= DM_LOGICAL_CANVAS_HEIGHT /
	       sc_get_selection_description_text_height());
	lt_shutdown();
	l10n_shutdown();

	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("level hover layout tests passed");
	return 0;
}
