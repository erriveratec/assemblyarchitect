#include <assert.h>

#include "../source/text_tx.c"
#include "../source/ui/run_result_rr.c"
#include "test_production_font.h"

static const int LARGE_FORMAT_MIN_WIDTH = 1920;

static void test_upper_right_layout(bool large_box)
{
	tx_text_box_options_t options = {
		.position = TX_UPPER_RIGHT_BOX,
		.large_box = large_box,
		.large_text = false
	};
	SDL_Rect box;
	assert(tx_get_text_box_rects(&options, &box, NULL, NULL));
	assert(box.w > 0 && box.h > 0);
	assert(box.x >= 0 && box.y >= 0);
	assert(box.x + box.w <= dm_get_logical_width());
	assert(box.y + box.h <= dm_get_logical_height());
	assert(dm_get_logical_width() - box.x - box.w == get_border_ofs());
	assert(box.y == get_border_ofs());
	SDL_Rect expected_size = tx_get_text_box_wh();
	if (large_box) {
		expected_size.w = LARGE_TEXT_BOX_W;
		expected_size.h = LARGE_TEXT_BOX_H;
	}
	assert(box.w == expected_size.w && box.h == expected_size.h);

	assert(g_run_result_layout_config.size == RUN_RESULT_BOX_LARGE);
	assert(g_run_result_layout_config.position == TX_CENTER_BOX);
	for (int success = 0; success <= 1; success++) {
		run_result_layout_t result;
		assert(rr_get_layout_for_size(RUN_RESULT_BOX_LARGE, success,
		                              &result, NULL));
		if (!large_box || dm_get_logical_width() >= LARGE_FORMAT_MIN_WIDTH) {
			assert(!rr_rects_overlap(box, result.box));
		}
	}
}

static void test_screen_layout(void)
{
	test_upper_right_layout(false);
	test_upper_right_layout(true);
}

static bool rect_contains(SDL_Rect outer, SDL_Rect inner)
{
	return inner.x >= outer.x && inner.y >= outer.y &&
	       inner.x + inner.w <= outer.x + outer.w &&
	       inner.y + inner.h <= outer.y + outer.h;
}

static bool rect_equal(SDL_Rect a, SDL_Rect b)
{
	return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static const tx_text_box_options_t TUTORIAL_BOXES[] = {
	{.position = TX_UPPER_RIGHT_BOX},
	{.position = TX_CENTER_UP_BOX},
	{.position = TX_LOWER_BOX},
	{.position = TX_UPPER_RIGHT_BOX, .large_box = true},
	{.position = TX_CENTER_RIGHT_BOX, .large_box = true},
	{.position = TX_CENTER_BOX, .large_box = true, .large_text = true},
};
static const size_t TUTORIAL_BOX_COUNT =
	sizeof(TUTORIAL_BOXES) / sizeof(TUTORIAL_BOXES[0]);

static tx_text_box_options_t with_regions(tx_text_box_options_t options,
                                          tx_text_box_regions_t regions)
{
	options.regions = regions;
	return options;
}

static void test_tutorial_region_contract(void)
{
	for (size_t index = 0; index < TUTORIAL_BOX_COUNT; index++) {
		tx_text_box_options_t base = TUTORIAL_BOXES[index];
		SDL_Rect box;
		SDL_Rect content;
		int text_height = 0;
		assert(tx_get_text_box_rects(&base, &box, &content, &text_height));

		/* Shared content regions keep the historical rectangle. */
		tx_text_box_layout_t shared;
		assert(tx_resolve_text_box_layout(&base, &shared));
		assert(rect_equal(shared.body, content) && !shared.has_footer);

		for (int footer = 0; footer <= 1; footer++) {
			tx_text_box_options_t options = with_regions(
				base, footer ? TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
				             : TX_TEXT_REGIONS_TUTORIAL_BODY);
			tx_text_box_layout_t layout;
			assert(tx_resolve_text_box_layout(&options, &layout));
			assert(rect_equal(layout.box, box));
			assert(rect_equal(layout.content, content));
			assert(layout.text_height == text_height);
			assert(layout.has_footer == (footer == 1));
			SDL_Rect body = layout.body;
			assert(body.w > 0 && body.h > 0);
			assert(rect_contains(content, body));
			assert(body.x - content.x >= TX_TUTORIAL_BODY_PADDING_X);
			assert(content.x + content.w - (body.x + body.w) >=
			       TX_TUTORIAL_BODY_PADDING_X);
			assert(body.y - content.y >= TX_TUTORIAL_BODY_PADDING_Y);
			assert(body.h >= text_height);
			if (!footer) {
				assert(content.y + content.h - (body.y + body.h) >=
				       TX_TUTORIAL_BODY_PADDING_Y);
				continue;
			}
			SDL_Rect foot = layout.footer;
			assert(foot.w > 0 && foot.h > 0);
			assert(rect_contains(content, foot));
			assert(!SDL_HasIntersection(&body, &foot));
			assert(foot.y - (body.y + body.h) >= TX_TUTORIAL_BODY_FOOTER_GAP);
			assert(content.y + content.h - (foot.y + foot.h) >=
			       TX_TUTORIAL_FOOTER_BOTTOM_INSET);
			assert(foot.h >= get_h_bottom_msg());
		}
	}

	tx_text_box_options_t invalid = {
		.position = TX_UPPER_RIGHT_BOX,
		.regions = (tx_text_box_regions_t)99
	};
	tx_text_box_layout_t untouched = {.text_height = -7};
	assert(!tx_resolve_text_box_layout(&invalid, &untouched));
	assert(untouched.text_height == -7);
	invalid.position = TX_BOX_MAX;
	invalid.regions = TX_TEXT_REGIONS_TUTORIAL_BODY;
	assert(!tx_resolve_text_box_layout(&invalid, &untouched));
	assert(!tx_resolve_text_box_layout(NULL, &untouched));
}

static void clear_screen(void)
{
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
}

/* True when any non-black pixel lies outside region. */
static bool screen_has_pixels_outside(SDL_Rect region, bool *any_inside)
{
	SDL_RenderFlush(g_renderer);
	assert(SDL_LockSurface(g_screen) == 0);
	bool outside = false;
	*any_inside = false;
	for (int y = 0; y < g_screen->h; y++) {
		const Uint32 *row = (const Uint32 *)(
			(const Uint8 *)g_screen->pixels + y * g_screen->pitch);
		for (int x = 0; x < g_screen->w; x++) {
			Uint8 r, g, b;
			SDL_GetRGB(row[x], g_screen->format, &r, &g, &b);
			if (r == 0 && g == 0 && b == 0) continue;
			SDL_Point point = {x, y};
			if (SDL_PointInRect(&point, &region)) *any_inside = true;
			else outside = true;
		}
	}
	SDL_UnlockSurface(g_screen);
	return outside;
}

static void assert_message_fits_body(const tx_text_box_layout_t *layout,
                                     const tx_styled_text_t *message)
{
	SDL_Rect body = layout->body;
	int text_height = layout->text_height;
	assert(message->row_count * text_height <= body.h);
	int first_top = INT_MAX;
	int last_bottom = INT_MIN;
	for (int row = 0; row < message->row_count; row++) {
		assert(message->rows[row].rendered_width <= body.w);
		for (int part = 0; part < message->rows[row].fragment_count; part++) {
			SDL_FRect destination;
			assert(tx_get_styled_fragment_destination(
				body, text_height, 0, 0.0f, message, row, part,
				&destination));
			assert(destination.x >= body.x && destination.y >= body.y);
			assert(destination.x + destination.w <= body.x + body.w + 1);
			assert(destination.y + destination.h <= body.y + body.h);
			if (row == 0 && destination.y < first_top) {
				first_top = (int)destination.y;
			}
			if (row == message->row_count - 1) {
				last_bottom = (int)(destination.y + destination.h);
			}
		}
	}
	/* The block is balanced as one unit inside the body. */
	assert(first_top != INT_MAX && last_bottom != INT_MIN);
	int top_space = first_top - body.y;
	int bottom_space = body.y + body.h - last_bottom;
	assert(abs(top_space - bottom_space) <= 1);
}

static const char *const FIXTURE_MESSAGES[][2] = {
	/* Short single line. */
	{"Inspect the processor state", "Inspecciona el estado del procesador"},
	/* Short grouped message with an explicit blank line and syntax row. */
	{"Route the value\n\n@syntax [ib] -> rax -> [ob]",
	 "Dirige el valor\n\n@syntax [ib] -> rax -> [ob]"},
	/* Wrapped multi-line paragraph. */
	{"MOV copies the source operand into the destination",
	 "MOV copia el operando de origen en el destino tras la ejecuci\xC3\xB3n"},
};

static void test_localized_message_containment(void)
{
	for (l10n_language_t language = L10N_ENGLISH; language <= L10N_SPANISH;
	     language++) {
		assert(l10n_set_language(language) == L10N_OK);
		tx_init_global_msgs();
		assert(g_gbl_msgs != NULL);
		for (size_t index = 0; index < TUTORIAL_BOX_COUNT; index++) {
			tx_text_box_options_t options = with_regions(
				TUTORIAL_BOXES[index], TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER);
			tx_text_box_layout_t layout;
			assert(tx_resolve_text_box_layout(&options, &layout));

			SDL_Rect hint;
			assert(tx_get_bottom_msg_bounds(&options, TX_MSG_CLICKANY, &hint));
			assert(rect_contains(layout.footer, hint));
			assert(hint.y >= layout.body.y + layout.body.h);
			int hint_center = 2 * hint.x + hint.w;
			int footer_center = 2 * layout.footer.x + layout.footer.w;
			assert(abs(hint_center - footer_center) <= 1);

			/* The dismissal hint draws only inside its footer. */
			clear_screen();
			tx_draw_bottom_msg_texture(&options, g_gbl_msgs[TX_MSG_CLICKANY]);
			bool drawn = false;
			assert(!screen_has_pixels_outside(layout.footer, &drawn));
			assert(drawn);

			/* Multilingual steps own a separate tutorial hint texture. */
			texture_array_t *step_hint =
				tx_create_tutorial_dismiss_hint_for_language(language);
			assert(step_hint != NULL);
			assert(tx_get_bottom_msg_texture_bounds(
				&options, step_hint, &hint));
			assert(rect_contains(layout.footer, hint));
			clear_screen();
			tx_draw_bottom_msg_texture(&options, step_hint);
			drawn = false;
			assert(!screen_has_pixels_outside(layout.footer, &drawn));
			assert(drawn);
			dw_free_texture_array(step_hint);

			tx_text_box_options_t no_footer = with_regions(
				options, TX_TEXT_REGIONS_TUTORIAL_BODY);
			assert(!tx_get_bottom_msg_bounds(
				&no_footer, TX_MSG_CLICKANY, &hint));

			size_t message_count =
				sizeof(FIXTURE_MESSAGES) / sizeof(FIXTURE_MESSAGES[0]);
			for (size_t message_index = 0; message_index < message_count;
			     message_index++) {
				for (int footer = 0; footer <= 1; footer++) {
					tx_text_box_options_t message_options = with_regions(
						options, footer ? TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
						                : TX_TEXT_REGIONS_TUTORIAL_BODY);
					tx_text_box_layout_t message_layout;
					assert(tx_resolve_text_box_layout(
						&message_options, &message_layout));
					tx_text_layout_info_t info = {0};
					tx_styled_text_t *message =
						tx_create_styled_text_box_message(
							&message_options,
							FIXTURE_MESSAGES[message_index][language],
							&info);
					assert(message != NULL && !info.overflowed);
					assert_message_fits_body(&message_layout, message);
					if (message_index == 2) {
						assert(message->row_count > 1);
					}
					tx_free_styled_text(message);
				}
			}
		}
		tx_destroy_global_msgs();
	}
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
}

static void test_oversized_message_stays_in_body(void)
{
	char text[4096] = "";
	for (int index = 0; index < 60; index++) {
		strcat(text, "Execution overflow diagnostic text ");
	}
	tx_text_box_options_t options = {
		.position = TX_UPPER_RIGHT_BOX,
		.regions = TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
	};
	tx_text_box_layout_t layout;
	assert(tx_resolve_text_box_layout(&options, &layout));
	tx_text_layout_info_t info = {0};
	tx_styled_text_t *message =
		tx_create_styled_text_box_message(&options, text, &info);
	assert(message != NULL);
	assert(info.overflowed && info.overflow_rows > 0);
	assert(info.visible_rows == layout.body.h / layout.text_height);
	clear_screen();
	tx_draw_styled_text(layout.body, layout.text_height, message, 0);
	bool drawn = false;
	assert(!screen_has_pixels_outside(layout.body, &drawn));
	assert(drawn);
	tx_free_styled_text(message);
}

static void test_unavailable_hint_draws_nothing(void)
{
	tx_text_box_options_t options = {
		.position = TX_CENTER_RIGHT_BOX,
		.large_box = true,
		.regions = TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
	};
	texture_t *missing[1] = {NULL};
	texture_array_t empty = {.t = missing, .size = 1};
	texture_array_t no_rows = {.t = missing, .size = 0};
	bool drawn = true;
	clear_screen();
	tx_draw_bottom_msg_texture(&options, &empty);
	tx_draw_bottom_msg_texture(&options, &no_rows);
	tx_draw_bottom_msg_texture(&options, NULL);
	options.regions = TX_TEXT_REGIONS_TUTORIAL_BODY;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	texture_array_t *hint = tx_create_tutorial_dismiss_hint_for_language(
		L10N_ENGLISH);
	assert(hint != NULL);
	tx_draw_bottom_msg_texture(&options, hint);
	dw_free_texture_array(hint);
	SDL_Rect nowhere = {0};
	assert(!screen_has_pixels_outside(nowhere, &drawn));
}

static void test_shared_bottom_message_baseline(void)
{
	tx_init_global_msgs();
	tx_text_box_options_t options = {
		.position = TX_CENTER_BOX,
		.large_box = true
	};
	SDL_Rect box;
	assert(tx_get_text_box_rects(&options, &box, NULL, NULL));
	SDL_Rect area = box;
	area.y += area.h / 2 - 2 * get_h_bottom_msg();
	SDL_Rect expected;
	assert(tx_get_wrapped_texture_bounds(
		area, get_h_bottom_msg(), g_gbl_msgs[TX_MSG_CLICKANY], &expected));
	SDL_Rect actual;
	assert(tx_get_bottom_msg_bounds(&options, TX_MSG_CLICKANY, &actual));
	assert(rect_equal(actual, expected));
	tx_destroy_global_msgs();
}

int main(void)
{
	test_screen_layout();
	test_tutorial_region_contract();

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
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);

	test_localized_message_containment();
	test_oversized_message_stays_in_body();
	test_unavailable_hint_draws_nothing();
	test_shared_bottom_message_baseline();

	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("text box layout tests passed");
	return 0;
}
