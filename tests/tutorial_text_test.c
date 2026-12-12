#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <SDL.h>
#include <SDL_ttf.h>

#include "dimensions_dm.h"
#include "ui/ui_metrics_um.h"
#include "ui/typography_ty.h"
#include "draw_dw.h"
#include "aux.h"
#include "arrow_ar.h"
#include "buffers_bf.h"
#include "sdl_config.h"
#include "text_tx.h"
#include "gameplay/highlight_animation_ha.h"
#include "gameplay/interaction_rules_ir.h"
#include "gameplay/win_condition_wc.h"
#include "code_window_cw.h"
#include "code_window_cw_internal.h"
#include "game_mechanics_mc.h"
#include "levels_lv.h"
#include "mouse_ms.h"
#include "instruction_window_iw.h"
#include "registers_rg.h"
#include "tutorial_tr.h"
#include "tutorial_tr_internal.h"
#include "gameplay/operand_feedback_of.h"
#include "ui/instruction_feedback_if.h"
#include "ui/tutorial_review_trv.h"
#include "localization_l10n.h"
#include "level_text_lt.h"
#include "utf8_u8.h"
#include "test_level_fixtures.h"
#include "test_production_font.h"
#include "test_protected_text.h"
#include "test_tutorial_validation.h"

#define g_challenge_text cw_get_challenge_text_for_testing()
static SDL_Color fragment_color(const tx_text_fragment_t *fragment);
static bool fail_challenge_creation;
static int challenge_factory_calls;
static int challenge_factory_option_errors;
static char challenge_factory_text[128];

static void assert_nonempty_valid_utf8(const char *text);
static void assert_protected_tutorial_text(const char *english,
                                           const char *spanish);

static tx_styled_text_t *test_challenge_text_factory(
	int width, int height, const char *text,
	const tx_styled_text_options_t *options)
{
	challenge_factory_calls++;
	if (width <= 0 || height <= 0 || text == NULL || options == NULL ||
	    options->highlight_arch_tokens || options->parse_authoring_prefixes ||
	    options->body_color.r != C_SILVERGREY.r ||
	    options->body_color.g != C_SILVERGREY.g ||
	    options->body_color.b != C_SILVERGREY.b ||
	    options->body_color.a != C_SILVERGREY.a) {
		challenge_factory_option_errors++;
	}
	snprintf(challenge_factory_text, sizeof(challenge_factory_text), "%s",
	         text != NULL ? text : "");
	if (fail_challenge_creation) {
		return NULL;
	}
	return tx_create_styled_text_for_width(width, height, text, options);
}

static size_t capture_challenge_diagnostic(const char *text, char *output,
											   size_t output_size)
{
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved_stderr = dup(STDERR_FILENO);
	assert(saved_stderr >= 0);
	assert(dup2(fileno(capture), STDERR_FILENO) >= 0);
	cw_set_challenge_text(text);
	fflush(stderr);
	assert(dup2(saved_stderr, STDERR_FILENO) >= 0);
	close(saved_stderr);
	rewind(capture);
	size_t bytes_read = fread(output, 1, output_size - 1, capture);
	output[bytes_read] = '\0';
	fclose(capture);
	return bytes_read;
}

static bool reconstruct_styled_rows(const tx_styled_text_t *message,
									char *output, size_t output_size)
{
	if (message == NULL || output == NULL || output_size == 0) {
		return false;
	}
	size_t written = 0;
	for (int row = 0; row < message->row_count; row++) {
		const tx_styled_row_t *styled_row = &message->rows[row];
		if (styled_row->fragment_count < 0 ||
		    (styled_row->fragment_count > 0 && styled_row->fragments == NULL)) {
			return false;
		}
		for (int fragment = 0; fragment < styled_row->fragment_count; fragment++) {
			if (styled_row->fragments[fragment].texture == NULL) {
				return false;
			}
		}
#ifdef TX_STYLED_TEXT_TESTING
		if (styled_row->test_text == NULL) {
			return false;
		}
		/* The row source preserves spaces that intentionally have no texture. */
		size_t row_length = strlen(styled_row->test_text);
		if (row_length >= output_size - written) {
			return false;
		}
		memcpy(output + written, styled_row->test_text, row_length);
		written += row_length;
#else
		return false;
#endif
	}
	output[written] = '\0';
	return true;
}

static void assert_production_challenge_recovery(const char *text,
											 char *reconstructed,
											 size_t reconstructed_size)
{
	cw_reset_challenge_text_factory();
	int calls_before = challenge_factory_calls;
	cw_set_challenge_text(text);
	bool created = g_challenge_text != NULL;
	bool content_matches = created && reconstruct_styled_rows(
		g_challenge_text, reconstructed, reconstructed_size) &&
		strcmp(reconstructed, text) == 0;
	bool colors_match = created;
	if (created) {
		for (int row = 0; row < g_challenge_text->row_count; row++) {
			for (int fragment = 0;
			     fragment < g_challenge_text->rows[row].fragment_count; fragment++) {
				SDL_Color color = fragment_color(
				    &g_challenge_text->rows[row].fragments[fragment]);
				colors_match &= color.r == C_SILVERGREY.r &&
				                color.g == C_SILVERGREY.g &&
				                color.b == C_SILVERGREY.b &&
				                color.a == C_SILVERGREY.a;
			}
		}
	}
	bool factory_unchanged = challenge_factory_calls == calls_before;
	cw_set_challenge_text("");
	bool cleared = g_challenge_text == NULL;
	cw_reset_challenge_text_factory();
	assert(created);
	assert(content_matches);
	assert(colors_match);
	assert(factory_unchanged);
	assert(cleared);
}

static tx_text_box_options_t g_options = {
	.position = TX_CENTER_BOX,
	.large_box = true,
	.large_text = false,
};

static tx_styled_text_t *create_message(const char *text)
{
	tx_styled_text_t *message =
	    tx_create_styled_text_box_message(&g_options, text, NULL);
	assert(message != NULL);
	return message;
}

static tx_styled_text_t *create_generic_message(const char *text,
												 SDL_Rect content,
												 const tx_styled_text_options_t *options)
{
	tx_styled_text_t *message = tx_create_styled_text(
		content, ty_message_height(), text, options, NULL);
	assert(message != NULL);
	return message;
}

static bool fragment_has_color(const tx_text_fragment_t *fragment,
							   SDL_Color expected)
{
	texture_t *texture = fragment->texture;
	int text_height = ty_message_height();
	int width = (int)((int64_t)texture->w * text_height / texture->h);
	SDL_Rect destination = {.x = 4, .y = 4, .w = width, .h = text_height};
	Uint32 *pixels = malloc((size_t)g_screen->pitch * g_screen->h);
	assert(pixels != NULL);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
	assert(dw_draw_texture_fit_h(destination, texture) == SUCCESS);
	assert(SDL_RenderReadPixels(g_renderer, NULL, g_screen->format->format,
	                           pixels, g_screen->pitch) == 0);
	bool found = false;
	for (int y = 0; y < g_screen->h && !found; y++) {
		for (int x = 0; x < g_screen->w; x++) {
			Uint8 red, green, blue, alpha;
			SDL_GetRGBA(pixels[(size_t)y * g_screen->w + x], g_screen->format,
			            &red, &green, &blue, &alpha);
			if (red == expected.r && green == expected.g &&
			    blue == expected.b && alpha == expected.a) {
				found = true;
				break;
			}
		}
	}
	free(pixels);
	return found;
}

static void assert_no_text_outside_content(SDL_Rect content)
{
	Uint32 *pixels = malloc((size_t)g_screen->pitch * g_screen->h);
	assert(pixels != NULL);
	assert(SDL_RenderReadPixels(g_renderer, NULL, g_screen->format->format,
	                           pixels, g_screen->pitch) == 0);
	const SDL_Color text_colors[] = {
		C_WHITE, C_TERMINAL_GREEN, C_AMBER, C_ORANGE};
	for (int y = 0; y < g_screen->h; y++) {
		for (int x = 0; x < g_screen->w; x++) {
			if (x >= content.x && x < content.x + content.w &&
			    y >= content.y && y < content.y + content.h) {
				continue;
			}
			Uint8 red, green, blue, alpha;
			SDL_GetRGBA(pixels[(size_t)y * g_screen->w + x], g_screen->format,
			            &red, &green, &blue, &alpha);
			for (size_t color = 0;
			     color < sizeof(text_colors) / sizeof(text_colors[0]); color++) {
				assert(red != text_colors[color].r ||
				       green != text_colors[color].g ||
				       blue != text_colors[color].b ||
				       alpha != text_colors[color].a);
			}
		}
	}
	free(pixels);
}

static void assert_color_sequence(const tx_styled_text_t *message,
								  const SDL_Color *expected, size_t expected_count)
{
	size_t color_index = 0;
	SDL_Color previous = {0};
	bool have_previous = false;
	for (int row_index = 0; row_index < message->row_count; row_index++) {
		const tx_styled_row_t *row = &message->rows[row_index];
		for (int fragment_index = 0; fragment_index < row->fragment_count;
		     fragment_index++) {
			const tx_text_fragment_t *fragment = &row->fragments[fragment_index];
			SDL_Color color = {0};
			const SDL_Color candidates[] = {
				C_WHITE, C_TERMINAL_GREEN, C_AMBER, C_ORANGE};
			bool classified = false;
			for (size_t candidate = 0;
			     candidate < sizeof(candidates) / sizeof(candidates[0]); candidate++) {
				if (fragment_has_color(fragment, candidates[candidate])) {
					color = candidates[candidate];
					classified = true;
					break;
				}
			}
			assert(classified);
			if (!have_previous || color.r != previous.r ||
			    color.g != previous.g || color.b != previous.b) {
				assert(color_index < expected_count);
				assert(color.r == expected[color_index].r &&
				       color.g == expected[color_index].g &&
				       color.b == expected[color_index].b);
				color_index++;
				previous = color;
				have_previous = true;
			}
		}
	}
	assert(color_index == expected_count);
}

static void test_inline_styles(void)
{
	const SDL_Color body_colors[] = {
		C_TERMINAL_GREEN, C_WHITE, C_TERMINAL_GREEN,
		C_WHITE, C_TERMINAL_GREEN};
	tx_styled_text_t *body = create_message("MOV transfers [ib] into rax");
	assert(body->row_count == 1);
	assert(body->rows[0].fragment_count == 5);
	assert_color_sequence(body, body_colors,
	                      sizeof(body_colors) / sizeof(body_colors[0]));
	tx_free_styled_text(body);

	const SDL_Color directive_colors[] = {
		C_AMBER, C_TERMINAL_GREEN, C_AMBER};
	tx_styled_text_t *directive =
	    create_message("@directive Assign rax operand");
	assert(directive->row_count == 1);
	assert_color_sequence(directive, directive_colors,
	                      sizeof(directive_colors) / sizeof(directive_colors[0]));
	tx_free_styled_text(directive);

	const SDL_Color warning_colors[] = {
		C_TERMINAL_GREEN, C_ORANGE, C_TERMINAL_GREEN, C_ORANGE};
	tx_styled_text_t *warning =
	    create_message("@warning [ob] remains empty after MOV execution");
	assert(warning->row_count >= 1);
	assert_color_sequence(warning, warning_colors,
	                      sizeof(warning_colors) / sizeof(warning_colors[0]));
	tx_free_styled_text(warning);

	tx_styled_text_t *syntax = create_message("@syntax MOV rax, [ib]");
	for (int row = 0; row < syntax->row_count; row++) {
		for (int fragment = 0; fragment < syntax->rows[row].fragment_count;
		     fragment++) {
			assert(fragment_has_color(&syntax->rows[row].fragments[fragment],
			                         C_TERMINAL_GREEN));
		}
	}
	tx_free_styled_text(syntax);
}

static void test_token_boundaries(void)
{
	const char *ordinary[] = {
		"MOVEMENT", "paraxial", "ib ob", "AZF", "myrax", "rax_value",
		"MOVable", "[ibx]", "[obx]", "ob", "[ib,", "[ib, ib]"
	};
	for (size_t index = 0; index < sizeof(ordinary) / sizeof(ordinary[0]); index++) {
		tx_styled_text_t *message = create_message(ordinary[index]);
		assert(message->rows[0].fragment_count == 1);
		assert(fragment_has_color(&message->rows[0].fragments[0], C_WHITE));
		tx_free_styled_text(message);
	}
	tx_styled_text_t *unknown_prefix = create_message("@unknown MOVEMENT");
	assert(unknown_prefix->rows[0].fragment_count == 1);
	assert(fragment_has_color(&unknown_prefix->rows[0].fragments[0], C_WHITE));
	tx_free_styled_text(unknown_prefix);

	tx_styled_text_t *punctuated = create_message("rax,");
	assert(punctuated->rows[0].fragment_count == 2);
	assert(fragment_has_color(&punctuated->rows[0].fragments[0],
	                         C_TERMINAL_GREEN));
	assert(fragment_has_color(&punctuated->rows[0].fragments[1], C_WHITE));
	tx_free_styled_text(punctuated);

	tx_styled_text_t *adjacent = create_message("MOV[ib]");
	assert(adjacent->rows[0].fragment_count == 2);
	assert(fragment_has_color(&adjacent->rows[0].fragments[0],
	                         C_TERMINAL_GREEN));
	assert(fragment_has_color(&adjacent->rows[0].fragments[1],
	                         C_TERMINAL_GREEN));
	tx_free_styled_text(adjacent);

	tx_styled_text_t *spaced = create_message("MOV rax");
	assert(spaced->rows[0].fragment_count == 2);
	assert(spaced->rows[0].fragments[1].x_offset >
	       spaced->rows[0].fragments[0].x_offset);
	tx_free_styled_text(spaced);

	tx_styled_text_t *all_tokens =
	    create_message("MOV ADD JMP CMP JE JNE rax rbx rcx rdx rdi [ib] [ob] ZF");
	for (int row = 0; row < all_tokens->row_count; row++) {
		for (int fragment = 0; fragment < all_tokens->rows[row].fragment_count;
		     fragment++) {
			assert(fragment_has_color(&all_tokens->rows[row].fragments[fragment],
			                         C_TERMINAL_GREEN));
		}
	}
	tx_free_styled_text(all_tokens);

	const char *punctuated_tokens[] = {"rax,", "(rbx)", "[ib].", "[ob]:"};
	for (size_t index = 0;
	     index < sizeof(punctuated_tokens) / sizeof(punctuated_tokens[0]); index++) {
		tx_styled_text_t *message = create_message(punctuated_tokens[index]);
		bool has_green_token = false;
		for (int fragment = 0; fragment < message->rows[0].fragment_count;
		     fragment++) {
			has_green_token |= fragment_has_color(
			    &message->rows[0].fragments[fragment], C_TERMINAL_GREEN);
		}
		assert(has_green_token);
		tx_free_styled_text(message);
	}

	tx_styled_text_t *line_prose = create_message("line of code");
	assert(line_prose->rows[0].fragment_count == 1);
	assert(fragment_has_color(&line_prose->rows[0].fragments[0], C_WHITE));
	tx_free_styled_text(line_prose);
}

static void test_generic_mixed_color_messages(void)
{
	SDL_Rect content = {.x = 0, .y = 0, .w = 1800, .h = 500};
	const tx_styled_text_options_t options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = false,
		.body_color = C_WHITE
	};
	tx_styled_text_t *message = create_generic_message(
		"Not enough items in the Output Buffer [ob] after run", content,
		&options);
	assert(message->row_count == 1);
	assert(message->rows[0].fragment_count == 3);
	assert(fragment_has_color(&message->rows[0].fragments[0], C_WHITE));
	assert(fragment_has_color(&message->rows[0].fragments[1], C_TERMINAL_GREEN));
	assert(fragment_has_color(&message->rows[0].fragments[2], C_WHITE));
	assert(message->rows[0].fragments[0].x_offset == 0);
	assert(message->rows[0].fragments[1].x_offset >
	       message->rows[0].fragments[0].x_offset);
	assert(message->rows[0].fragments[2].x_offset >
	       message->rows[0].fragments[1].x_offset);
	tx_free_styled_text(message);

	message = create_generic_message(
		"A value cannot be recovered if the Input Buffer [ib] is empty",
		content, &options);
	assert(message->rows[0].fragment_count == 3);
	assert(fragment_has_color(&message->rows[0].fragments[0], C_WHITE));
	assert(fragment_has_color(&message->rows[0].fragments[1], C_TERMINAL_GREEN));
	assert(fragment_has_color(&message->rows[0].fragments[2], C_WHITE));
	tx_free_styled_text(message);

	message = create_generic_message(
		"Move [ib] into rax, then copy rax to [ob]", content, &options);
	assert(message->row_count == 1);
	assert(message->rows[0].fragment_count == 8);
	const SDL_Color expected[] = {
		C_WHITE, C_TERMINAL_GREEN, C_WHITE, C_TERMINAL_GREEN,
		C_WHITE, C_TERMINAL_GREEN, C_WHITE, C_TERMINAL_GREEN
	};
	assert_color_sequence(message, expected,
	                      sizeof(expected) / sizeof(expected[0]));
	tx_free_styled_text(message);
}

static SDL_Color fragment_color(const tx_text_fragment_t *fragment)
{
	const SDL_Color candidates[] = {
		C_WHITE, C_SILVERGREY, C_GREY, C_TERMINAL_GREEN, C_AMBER, C_ORANGE};
	for (size_t index = 0; index < sizeof(candidates) / sizeof(candidates[0]);
	     index++) {
		if (fragment_has_color(fragment, candidates[index])) {
			return candidates[index];
		}
	}
	assert(false);
	return C_WHITE;
}

static void assert_all_fragments_color(const tx_styled_text_t *message,
									  SDL_Color expected)
{
	for (int row = 0; row < message->row_count; row++) {
		for (int fragment = 0; fragment < message->rows[row].fragment_count;
		     fragment++) {
			assert(fragment_color(&message->rows[row].fragments[fragment]).r ==
			       expected.r);
			assert(fragment_color(&message->rows[row].fragments[fragment]).g ==
			       expected.g);
			assert(fragment_color(&message->rows[row].fragments[fragment]).b ==
			       expected.b);
		}
	}
}

static void assert_rect_equal(SDL_Rect actual, SDL_Rect expected)
{
	assert(actual.x == expected.x);
	assert(actual.y == expected.y);
	assert(actual.w == expected.w);
	assert(actual.h == expected.h);
}

static Uint32 *read_screen_pixels(void)
{
	Uint32 *pixels = malloc((size_t)g_screen->pitch * g_screen->h);
	assert(pixels != NULL);
	assert(SDL_RenderReadPixels(g_renderer, NULL, g_screen->format->format,
	                           pixels, g_screen->pitch) == 0);
	return pixels;
}

static bool pixel_matches(Uint32 pixel, SDL_Color color)
{
	Uint8 red, green, blue, alpha;
	SDL_GetRGBA(pixel, g_screen->format, &red, &green, &blue, &alpha);
	return red == color.r && green == color.g && blue == color.b &&
	       alpha == color.a;
}

static void clear_test_surface(void)
{
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
}

static void test_pulsed_challenge_geometry(void)
{
	static const char challenge[] =
	    "Move the value\nfrom the Input\nBuffer [ib] to\n"
	    "    the Output\n    Buffer [ob]";
	SDL_Rect stage_box = cw_get_stage_code_box();
	cw_set_code_box(stage_box);
	cw_set_challenge_text(challenge);
	assert(g_challenge_text != NULL && g_challenge_text->row_count > 1);
	cw_set_scroll_box(stage_box);
	SDL_Rect content = cw_get_text_box_rect();
	int text_height = ty_message_height();
	assert(content.w > 0 && content.h > 0 && text_height > 0);

	SDL_Rect zero_bounds;
	assert(tx_get_styled_text_pulsed_bounds(
	    content, text_height, 0.0f, g_challenge_text, &zero_bounds));
	assert_rect_equal(zero_bounds, content);
	clear_test_surface();
	tx_draw_styled_text(content, text_height, g_challenge_text, 0);
	Uint32 *normal_pixels = read_screen_pixels();
	clear_test_surface();
	tx_draw_styled_text_pulsed(content, text_height, 0.0f, g_challenge_text);
	Uint32 *zero_pulse_pixels = read_screen_pixels();
	assert(memcmp(normal_pixels, zero_pulse_pixels,
	              (size_t)g_screen->pitch * g_screen->h) == 0);
	free(normal_pixels);
	free(zero_pulse_pixels);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_FALSE);

	float animation_limit = cw_get_challenge_highlight_limit();
	assert(isfinite(animation_limit) && animation_limit > 0.0f);
	ha_reset();
	int frame = 0;
	while (ha_get_progress() < 1.0f && frame++ < 1000) {
		ha_begin_frame();
	}
	assert(ha_get_progress() == 1.0f);
	float maximum_pulse = ha_get_value(animation_limit);
	assert(maximum_pulse == animation_limit);

	const tx_styled_row_t *first_challenge_row = &g_challenge_text->rows[0];
	assert(first_challenge_row->fragment_count > 0);
	const tx_text_fragment_t *leading_fragment =
	    &first_challenge_row->fragments[0];
#ifdef TX_STYLED_TEXT_TESTING
	assert(first_challenge_row->test_text != NULL);
	assert(first_challenge_row->test_text[0] == 'M');
#endif
	SDL_Rect challenge_bounds;
	assert(tx_get_styled_text_pulsed_bounds(
	    content, text_height, maximum_pulse, g_challenge_text,
	    &challenge_bounds));
	SDL_Rect challenge_frame;
	assert(cw_calculate_challenge_frame_rect(
	    challenge_bounds, stage_box, um_border_width(), &challenge_frame));
	assert(challenge_frame.x ==
	       (challenge_bounds.x - um_border_width() < stage_box.x
	            ? stage_box.x : challenge_bounds.x - um_border_width()));
	assert(challenge_frame.y ==
	       (challenge_bounds.y - um_border_width() < stage_box.y
	            ? stage_box.y : challenge_bounds.y - um_border_width()));
	assert((int64_t)challenge_frame.x + challenge_frame.w ==
	       ((int64_t)challenge_bounds.x + challenge_bounds.w + um_border_width() >
	                (int64_t)stage_box.x + stage_box.w
	            ? (int64_t)stage_box.x + stage_box.w
	            : (int64_t)challenge_bounds.x + challenge_bounds.w +
	                  um_border_width()));
	assert((int64_t)challenge_frame.y + challenge_frame.h ==
	       ((int64_t)challenge_bounds.y + challenge_bounds.h + um_border_width() >
	                (int64_t)stage_box.y + stage_box.h
	            ? (int64_t)stage_box.y + stage_box.h
	            : (int64_t)challenge_bounds.y + challenge_bounds.h +
	                  um_border_width()));
	SDL_FRect first_destination = {
		.x = (float)(content.x +
		    (content.w - first_challenge_row->rendered_width *
		     ((double)text_height + maximum_pulse) / text_height) / 2.0 +
		    leading_fragment->x_offset *
		    ((double)text_height + maximum_pulse) / text_height),
		.y = 0.0f,
		.w = 0.0f,
		.h = (float)((double)text_height + maximum_pulse)
	};
	double first_y = content.y;
	if (g_challenge_text->row_count <= content.h / text_height) {
		first_y += (content.h - g_challenge_text->row_count *
		            ((double)text_height + maximum_pulse)) / 2.0;
	}
	first_destination.y = (float)(first_y + maximum_pulse / 2.0f);
	first_destination.w = (float)(leading_fragment->texture->w *
	                              first_destination.h) /
	                       leading_fragment->texture->h;
	assert(floor(first_destination.x) >= challenge_bounds.x);
	assert(ceil(first_destination.x + first_destination.w) <=
	       (double)challenge_bounds.x + challenge_bounds.w);
	assert(floor(first_destination.y) >= challenge_bounds.y);
	assert(ceil(first_destination.y + first_destination.h) <=
	       (double)challenge_bounds.y + challenge_bounds.h);

	/* Stretch the first M-bearing fragment to the measured content width. */
	tx_text_fragment_t leading_only_fragment = *leading_fragment;
	tx_styled_row_t leading_only_row = {
		.fragments = &leading_only_fragment,
		.fragment_count = 1,
		.rendered_width = content.w
	};
	tx_styled_text_t leading_only_message = {
		.rows = &leading_only_row,
		.row_count = 1
	};
	SDL_Rect enlarged_bounds;
	assert(tx_get_styled_text_pulsed_bounds(
	    content, text_height, maximum_pulse, &leading_only_message,
	    &enlarged_bounds));
	assert(enlarged_bounds.x < content.x);
	clear_test_surface();
	tx_draw_styled_text_pulsed(content, text_height, maximum_pulse,
	                           &leading_only_message);
	Uint32 *enlarged_pixels = read_screen_pixels();
	bool found_left_m_pixel = false;
	for (int y = enlarged_bounds.y;
	     y < g_screen->h && y < enlarged_bounds.y + enlarged_bounds.h; y++) {
		for (int x = enlarged_bounds.x; x < content.x; x++) {
			if (pixel_matches(enlarged_pixels[
			        (size_t)y * (g_screen->pitch / (int)sizeof(Uint32)) + x],
			        C_SILVERGREY)) {
				found_left_m_pixel = true;
				break;
			}
		}
		if (found_left_m_pixel) break;
	}
	free(enlarged_pixels);
	assert(found_left_m_pixel);

	const tx_styled_text_options_t plain_options = {
		.highlight_arch_tokens = false,
		.parse_authoring_prefixes = false,
		.body_color = C_SILVERGREY
	};
	tx_styled_text_t *wide_text = tx_create_styled_text_for_width(
	    1000, text_height, "MMMMMMMMMM", &plain_options);
	tx_styled_text_t *narrow_text = tx_create_styled_text_for_width(
	    1000, text_height, "M", &plain_options);
	assert(wide_text != NULL && narrow_text != NULL);
	assert(wide_text->row_count == 1 && narrow_text->row_count == 1);
	const tx_styled_row_t *wide_source = &wide_text->rows[0];
	const tx_styled_row_t *narrow_source = &narrow_text->rows[0];
	assert(wide_source->fragment_count == 1 &&
	       narrow_source->fragment_count == 1);
	SDL_Rect maximum_content = {
		.x = 300,
		.y = 200,
		.w = wide_source->rendered_width,
		.h = text_height
	};
	SDL_Rect maximum_bounds;
	assert(tx_get_styled_text_pulsed_bounds(
	    maximum_content, text_height, maximum_pulse, wide_text,
	    &maximum_bounds));
	assert(maximum_bounds.x < maximum_content.x);
	assert(maximum_bounds.x + maximum_bounds.w >
	       maximum_content.x + maximum_content.w);
	int left_expansion = maximum_content.x - maximum_bounds.x;
	int right_expansion = maximum_bounds.x + maximum_bounds.w -
	                      maximum_content.x - maximum_content.w;
	assert(abs(left_expansion - right_expansion) <= 1);

	SDL_Rect multi_content = {
		.x = 300,
		.y = 250,
		.w = wide_source->rendered_width,
		.h = 2 * text_height
	};
	tx_text_fragment_t multiple_fragments[] = {
		wide_source->fragments[0],
		narrow_source->fragments[0]
	};
	tx_text_fragment_t narrow_row_fragment = narrow_source->fragments[0];
	tx_styled_row_t multiple_rows[] = {
		{
			.fragments = multiple_fragments,
			.fragment_count = 2,
			.rendered_width = wide_source->rendered_width +
			                   narrow_source->rendered_width
		},
		{
			.fragments = &narrow_row_fragment,
			.fragment_count = 1,
			.rendered_width = narrow_source->rendered_width
		}
	};
	multiple_fragments[1].x_offset = wide_source->rendered_width;
	tx_styled_text_t multi_message = {
		.rows = multiple_rows,
		.row_count = 2
	};
	SDL_Rect multi_bounds;
	assert(tx_get_styled_text_pulsed_bounds(
	    multi_content, text_height, maximum_pulse, &multi_message,
	    &multi_bounds));
	double scale = ((double)text_height + maximum_pulse) / text_height;
	double expected_left = floor(multi_content.x +
	    (multi_content.w - multiple_rows[0].rendered_width * scale) / 2.0);
	float destination_height = (float)((double)text_height + maximum_pulse);
	float first_x = (float)(multi_content.x +
	    (multi_content.w - multiple_rows[0].rendered_width * scale) / 2.0);
	float first_width = (float)(multiple_fragments[0].texture->w *
	    destination_height) / multiple_fragments[0].texture->h;
	float second_x = (float)(multi_content.x +
	    (multi_content.w - multiple_rows[0].rendered_width * scale) / 2.0 +
	    multiple_fragments[1].x_offset * scale);
	float second_width = (float)(multiple_fragments[1].texture->w *
	    destination_height) / multiple_fragments[1].texture->h;
	float narrow_row_x = (float)(multi_content.x +
	    (multi_content.w - multiple_rows[1].rendered_width * scale) / 2.0);
	float narrow_row_width = (float)(multiple_fragments[1].texture->w *
	    destination_height) / multiple_fragments[1].texture->h;
	double expected_right = ceil(fmax(
	    (double)multi_content.x + multi_content.w,
	    fmax(first_x + first_width,
	         fmax(second_x + second_width,
	              narrow_row_x + narrow_row_width))));
	assert(multi_bounds.x == (int)expected_left);
	assert(multi_bounds.x + multi_bounds.w == (int)expected_right);
	double expected_top = floor(multi_content.y - maximum_pulse / 2.0);
	double expected_bottom = ceil(multi_content.y + 2.0 * text_height +
	                             1.5 * maximum_pulse);
	assert(multi_bounds.y == (int)expected_top);
	assert(multi_bounds.y + multi_bounds.h == (int)expected_bottom);
	tx_free_styled_text(wide_text);
	tx_free_styled_text(narrow_text);

	SDL_Rect parent_clip = {
		.x = content.x + content.w / 2,
		.y = content.y,
		.w = content.w,
		.h = content.h + (int)(g_challenge_text->row_count * maximum_pulse) + 10
	};
	assert(SDL_RenderSetClipRect(g_renderer, &parent_clip) == 0);
	clear_test_surface();
	assert(SDL_RenderSetClipRect(g_renderer, &parent_clip) == 0);
	tx_draw_styled_text_pulsed(content, text_height, maximum_pulse,
	                           &leading_only_message);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_TRUE);
	SDL_Rect restored_clip;
	SDL_RenderGetClipRect(g_renderer, &restored_clip);
	assert_rect_equal(restored_clip, parent_clip);
	SDL_Rect expected_intersection;
	assert(SDL_IntersectRect(&parent_clip, &enlarged_bounds,
	                         &expected_intersection));
	Uint32 *parent_pixels = read_screen_pixels();
	for (int y = 0; y < g_screen->h; y++) {
		for (int x = 0; x < g_screen->w; x++) {
			bool inside_parent = x >= parent_clip.x &&
			                     x < parent_clip.x + parent_clip.w &&
			                     y >= parent_clip.y &&
			                     y < parent_clip.y + parent_clip.h;
			Uint32 pixel = parent_pixels[
			    (size_t)y * (g_screen->pitch / (int)sizeof(Uint32)) + x];
			if (!inside_parent) {
				assert(pixel_matches(pixel, (SDL_Color){0, 0, 0, 255}));
			}
		}
	}
	free(parent_pixels);

	SDL_Rect disjoint_clip = {
		.x = 0,
		.y = 0,
		.w = content.x > 0 ? content.x : 1,
		.h = content.y > 0 ? content.y : 1
	};
	assert(SDL_RenderSetClipRect(g_renderer, &disjoint_clip) == 0);
	clear_test_surface();
	assert(SDL_RenderSetClipRect(g_renderer, &disjoint_clip) == 0);
	tx_draw_styled_text_pulsed(content, text_height, maximum_pulse,
	                           &leading_only_message);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_TRUE);
	SDL_RenderGetClipRect(g_renderer, &restored_clip);
	assert_rect_equal(restored_clip, disjoint_clip);
	Uint32 *empty_pixels = read_screen_pixels();
	for (int y = 0; y < g_screen->h; y++) {
		for (int x = 0; x < g_screen->w; x++) {
			assert(pixel_matches(empty_pixels[
			    (size_t)y * (g_screen->pitch / (int)sizeof(Uint32)) + x],
			    (SDL_Color){0, 0, 0, 255}));
		}
	}
	free(empty_pixels);
	assert(SDL_RenderSetClipRect(g_renderer, NULL) == 0);

	SDL_Rect invalid_bounds;
	SDL_Rect bounds_sentinel = {.x = 17, .y = 23, .w = 31, .h = 47};
	invalid_bounds = bounds_sentinel;
	if (!tx_get_styled_text_pulsed_bounds(
	        content, text_height, -1.0f, g_challenge_text, &invalid_bounds)) {
		assert_rect_equal(invalid_bounds, bounds_sentinel);
	} else {
		assert(!"Invalid bounds input unexpectedly succeeded");
	}
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, NAN, g_challenge_text, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, INFINITY, g_challenge_text, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, FLT_MAX, g_challenge_text, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, 0, 0.0f, g_challenge_text, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    (SDL_Rect){.x = content.x, .y = content.y, .w = 0, .h = content.h},
	    text_height, 0.0f, g_challenge_text, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    (SDL_Rect){.x = INT_MAX - 2, .y = content.y, .w = 10, .h = content.h},
	    text_height, 0.0f, g_challenge_text, &invalid_bounds));
	tx_styled_text_t invalid_message = {.rows = NULL, .row_count = 1};
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, 0.0f, &invalid_message, &invalid_bounds));
	tx_text_fragment_t null_texture_fragment = {.texture = NULL};
	tx_styled_row_t null_texture_row = {
		.fragments = &null_texture_fragment,
		.fragment_count = 1,
		.rendered_width = 1
	};
	tx_styled_text_t null_texture_message = {
		.rows = &null_texture_row,
		.row_count = 1
	};
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, 0.0f, &null_texture_message, &invalid_bounds));
	assert(!tx_get_styled_text_pulsed_bounds(
	    content, text_height, 0.0f, NULL, &invalid_bounds));
	cw_set_challenge_text("");
}

static void test_highlighting_policy_and_defaults(void)
{
	const char *text = "Move [ib] into rax, then write rax to [ob]";
	SDL_Rect content = {.x = 0, .y = 0, .w = 360, .h = 500};
	const tx_styled_text_options_t disabled_options = {
		.highlight_arch_tokens = false,
		.parse_authoring_prefixes = false,
		.body_color = C_SILVERGREY
	};
	const tx_styled_text_options_t enabled_options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = false,
		.body_color = C_SILVERGREY
	};
	tx_styled_text_t *disabled = create_generic_message(
		text, content, &disabled_options);
	tx_styled_text_t *enabled = create_generic_message(
		text, content, &enabled_options);
	assert(disabled->row_count > 1);
	assert(enabled->row_count == disabled->row_count);
	for (int row = 0; row < disabled->row_count; row++) {
		int width_delta = abs(disabled->rows[row].rendered_width -
		                      enabled->rows[row].rendered_width);
		assert(width_delta <= enabled->rows[row].fragment_count + 1);
		assert(disabled->rows[row].rendered_width <= content.w);
		assert(enabled->rows[row].rendered_width <= content.w);
	}
	assert_all_fragments_color(disabled, C_SILVERGREY);
	bool found_green = false;
	for (int row = 0; row < enabled->row_count; row++) {
		for (int fragment = 0; fragment < enabled->rows[row].fragment_count;
		     fragment++) {
			SDL_Color color = fragment_color(&enabled->rows[row].fragments[fragment]);
			if (color.g == C_TERMINAL_GREEN.g &&
			    color.r == C_TERMINAL_GREEN.r &&
			    color.b == C_TERMINAL_GREEN.b) {
				found_green = true;
			} else {
				assert(color.r == C_SILVERGREY.r &&
				       color.g == C_SILVERGREY.g &&
				       color.b == C_SILVERGREY.b);
			}
		}
	}
	assert(found_green);
	tx_free_styled_text(disabled);
	tx_free_styled_text(enabled);

	tx_styled_text_t *default_message = tx_create_styled_text(
		(SDL_Rect){.x = 0, .y = 0, .w = 1000, .h = 200},
		ty_message_height(), "rax", NULL, NULL);
	assert(default_message != NULL);
	assert_all_fragments_color(default_message, C_WHITE);
	tx_free_styled_text(default_message);
}

static void test_challenge_and_hover_policies(void)
{
	cw_reset_challenge_text_factory();
	cw_create_code_list();
	const char *first_challenge =
		"Move [ib] into rax, execute MOV, and write to [ob]";
	char reconstructed[512];
	cw_set_challenge_text(first_challenge);
	assert(g_challenge_text != NULL);
	assert(reconstruct_styled_rows(g_challenge_text, reconstructed,
	                               sizeof(reconstructed)));
	assert(strcmp(reconstructed, first_challenge) == 0);
	assert_all_fragments_color(g_challenge_text, C_SILVERGREY);
	tx_draw_styled_text_pulsed(
		(SDL_Rect){.x = 100, .y = 100, .w = 700, .h = 300},
		ty_message_height(), 4.0f, g_challenge_text);
	assert_all_fragments_color(g_challenge_text, C_SILVERGREY);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_FALSE);

	int first_row_count = g_challenge_text->row_count;
	const char *replacement_challenge = "MOV rax [ib] [ob]";
	cw_set_challenge_text(replacement_challenge);
	assert(g_challenge_text != NULL);
	assert_all_fragments_color(g_challenge_text, C_SILVERGREY);
	assert(reconstruct_styled_rows(g_challenge_text, reconstructed,
	                               sizeof(reconstructed)));
	assert(strcmp(reconstructed, replacement_challenge) == 0);
	assert(strstr(reconstructed, "execute MOV") == NULL);
	assert(g_challenge_text->row_count < first_row_count);
	int calls_before_empty = challenge_factory_calls;
	cw_set_challenge_text_factory(test_challenge_text_factory);
	char diagnostic[256];
	size_t diagnostic_length =
		capture_challenge_diagnostic("", diagnostic, sizeof(diagnostic));
	cw_reset_challenge_text_factory();
	assert(g_challenge_text == NULL);
	assert(diagnostic_length == 0);
	assert(challenge_factory_calls == calls_before_empty);
	cw_set_challenge_text_factory(test_challenge_text_factory);
	diagnostic_length =
		capture_challenge_diagnostic("", diagnostic, sizeof(diagnostic));
	cw_reset_challenge_text_factory();
	assert(g_challenge_text == NULL);
	assert(diagnostic_length == 0);
	assert(challenge_factory_calls == calls_before_empty);
	cw_set_challenge_text_factory(test_challenge_text_factory);
	fail_challenge_creation = true;
	int calls_before_failure = challenge_factory_calls;
	diagnostic_length = capture_challenge_diagnostic(
		"non-empty allocation failure", diagnostic, sizeof(diagnostic));
	cw_reset_challenge_text_factory();
	assert(g_challenge_text == NULL);
	assert(diagnostic_length > 0);
	assert(strcmp(diagnostic,
	              "Unable to create styled challenge text\n") == 0);
	assert(challenge_factory_calls == calls_before_failure + 1);
	assert(challenge_factory_option_errors == 0);
	assert(strcmp(challenge_factory_text,
	              "non-empty allocation failure") == 0);
	fail_challenge_creation = false;
	assert_production_challenge_recovery(replacement_challenge,
	                                     reconstructed, sizeof(reconstructed));
	cw_set_challenge_text_factory(test_challenge_text_factory);
	cw_reset_challenge_text_factory();
	assert_production_challenge_recovery(replacement_challenge,
	                                     reconstructed, sizeof(reconstructed));
	cw_set_challenge_text_factory(test_challenge_text_factory);
	cw_set_challenge_text_factory(NULL);
	assert_production_challenge_recovery(replacement_challenge,
	                                     reconstructed, sizeof(reconstructed));
	cw_destroy_code_window_assets();
	assert(g_challenge_text == NULL);
	cw_reset_challenge_text_factory();

	tx_set_and_allocate_msgs_array(1);
	const tx_styled_text_options_t hover_options = {
		.highlight_arch_tokens = false,
		.parse_authoring_prefixes = false,
		.body_color = C_GREY
	};
	tx_set_message_in_array(0, "rax [ib]", 1000, ty_message_height());
	tx_styled_text_t *legacy_message = tx_get_message_texture(0);
	assert(legacy_message != NULL);
	assert_all_fragments_color(legacy_message, C_WHITE);
	tx_set_single_line_message(0, "rax [ib]");
	legacy_message = tx_get_message_texture(0);
	assert(legacy_message != NULL);
	assert_all_fragments_color(legacy_message, C_WHITE);
	tx_set_styled_message_in_array(0, "Use rax with [ib]", 1000,
	                               ty_message_height(), &hover_options);
	legacy_message = tx_get_message_texture(0);
	assert(legacy_message != NULL);
	assert_all_fragments_color(legacy_message, C_GREY);
	tx_set_styled_single_line_message(0, "Use rax with [ib]",
	                                  ty_message_height(), &hover_options);
	tx_styled_text_t *hover = tx_get_message_texture(0);
	assert(hover != NULL);
	assert_all_fragments_color(hover, C_GREY);
	tx_set_styled_text_alpha(hover, 96);
	for (int row = 0; row < hover->row_count; row++) {
		for (int fragment = 0; fragment < hover->rows[row].fragment_count;
		     fragment++) {
			Uint8 alpha = 255;
			assert(SDL_GetTextureAlphaMod(
			           hover->rows[row].fragments[fragment].texture->texture,
			           &alpha) == 0);
			assert(alpha == 96);
		}
	}
	tx_free_level_text_textures();
}

static void test_blank_wrap_and_overflow(void)
{
	tx_styled_text_t *blank = create_message("first\n\nlast");
	assert(blank->row_count == 3);
	assert(blank->rows[1].fragment_count == 0);
	tx_free_styled_text(blank);

	SDL_Rect content;
	int text_height = 0;
	assert(tx_get_text_box_rects(&g_options, NULL, &content, &text_height));
	char wrapped_text[512] = {0};
	for (int index = 0; index < 8; index++) {
		strcat(wrapped_text, "prose MOV rax [ib] explanatory text ");
	}
	tx_styled_text_t *wrapped = create_message(wrapped_text);
	assert(wrapped->row_count > 1);
	bool found_wrapped_architecture_token = false;
	for (int row = 0; row < wrapped->row_count; row++) {
		assert(wrapped->rows[row].rendered_width <= content.w);
		for (int fragment = 0; fragment < wrapped->rows[row].fragment_count;
		     fragment++) {
			found_wrapped_architecture_token |= fragment_has_color(
			    &wrapped->rows[row].fragments[fragment], C_TERMINAL_GREEN);
		}
	}
	assert(found_wrapped_architecture_token);
	tx_free_styled_text(wrapped);

	char long_word[401];
	memset(long_word, 'x', sizeof(long_word) - 1);
	long_word[sizeof(long_word) - 1] = '\0';
	tx_styled_text_t *long_message = create_message(long_word);
	assert(long_message->row_count > 1);
	for (int row = 0; row < long_message->row_count; row++) {
		assert(long_message->rows[row].rendered_width <= content.w);
	}
	tx_free_styled_text(long_message);

	char overflow_text[256] = {0};
	for (int index = 0; index < 20; index++) {
		strcat(overflow_text, "row");
		if (index != 19) {
			strcat(overflow_text, "\n");
		}
	}
	tx_text_layout_info_t layout = {0};
	tx_styled_text_t *overflow = tx_create_styled_text_box_message(
	    &g_options, overflow_text, &layout);
	assert(overflow != NULL);
	assert(layout.required_rows == 20);
	assert(layout.visible_rows == content.h / text_height);
	assert(layout.overflow_rows == layout.required_rows - layout.visible_rows);
	assert(layout.overflowed);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
	tx_draw_styled_text_box_message(&g_options, overflow, TX_NONE);
	assert(SDL_RenderIsClipEnabled(g_renderer) == SDL_FALSE);
	assert_no_text_outside_content(content);
	SDL_RenderPresent(g_renderer);
	tx_free_styled_text(overflow);
}

static void test_execution_control_highlights(void)
{
	int targets = 0;
	char immediate_highlight[] = "immediate";
	assert(tr_parse_highlights(immediate_highlight, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_IMMEDIATES);

	char register_immediate_highlights[] = "register, immediate";
	assert(tr_parse_highlights(register_immediate_highlights, &targets));
	assert(targets == (TUTORIAL_HIGHLIGHT_REGISTERS |
	                   TUTORIAL_HIGHLIGHT_IMMEDIATES));
	char unknown_immediate[] = "immedate";
	assert(!tr_parse_highlights(unknown_immediate, &targets));

	char zero_flag_highlight[] = "zero_flag";
	assert(tr_parse_highlights(zero_flag_highlight, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_ZERO_FLAG);

	char composed_highlights[] = "register, zero_flag, output_buffer";
	assert(tr_parse_highlights(composed_highlights, &targets));
	assert(targets == (TUTORIAL_HIGHLIGHT_REGISTERS |
	                   TUTORIAL_HIGHLIGHT_ZERO_FLAG |
	                   TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER));

	char zf_alias[] = "zf";
	assert(!tr_parse_highlights(zf_alias, &targets));
	char zero_flags_near_match[] = "zero_flags";
	assert(!tr_parse_highlights(zero_flags_near_match, &targets));
	char flag_alias[] = "flag";
	assert(!tr_parse_highlights(flag_alias, &targets));

	char step_highlight[] = "step";
	assert(tr_parse_highlights(step_highlight, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_STEP);

	char fast_highlight[] = "fast";
	assert(tr_parse_highlights(fast_highlight, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_FAST);

	char both_highlights[] = "step,fast";
	assert(tr_parse_highlights(both_highlights, &targets));
	assert(targets == (TUTORIAL_HIGHLIGHT_STEP | TUTORIAL_HIGHLIGHT_FAST));

	char mixed_highlights[] = "register, step, fast";
	assert(tr_parse_highlights(mixed_highlights, &targets));
	assert(targets == (TUTORIAL_HIGHLIGHT_REGISTERS |
	                   TUTORIAL_HIGHLIGHT_STEP |
	                   TUTORIAL_HIGHLIGHT_FAST));

	char unknown_step[] = "steps";
	assert(!tr_parse_highlights(unknown_step, &targets));
	char unknown_fast[] = "fas";
	assert(!tr_parse_highlights(unknown_fast, &targets));

}

static void test_operand_feedback_styled_layout(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	tx_init_global_msgs();
	texture_t *legacy_instruction_header = tx_get_header_texture(TX_INS);
	texture_t *feedback_header = tx_get_header_texture(TX_INS_FEEDBACK);
	assert(legacy_instruction_header != NULL &&
	       legacy_instruction_header->texture != NULL);
	assert(feedback_header != NULL && feedback_header->texture != NULL);
	assert(feedback_header != legacy_instruction_header);

	FILE *tutorial_fixture = tmpfile();
	assert(tutorial_fixture != NULL);
	static const char tutorial_text[] =
		"[tutorial]\nformat = 1\n[legacy_instruction]\n"
		"box = center\nheader = instruction\ndismiss = none\n"
		"text_begin\nLegacy tutorial header\ntext_end\n";
	assert(fwrite(tutorial_text, 1, sizeof(tutorial_text) - 1,
	              tutorial_fixture) == sizeof(tutorial_text) - 1);
	rewind(tutorial_fixture);
	assert(tr_load_tutorial_stream_for_testing(
		tutorial_fixture, "legacy-instruction-header-test"));
	fclose(tutorial_fixture);
	const tutorial_step_t *legacy_step = tr_get_named_step("legacy_instruction");
	assert(legacy_step != NULL);
	assert(legacy_step->header == TUTORIAL_HEADER_INSTRUCTION);
	assert(tx_get_header_texture(TX_NONE + legacy_step->header) ==
	       legacy_instruction_header);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
	tr_render_step("legacy_instruction");
	tr_clear();

	static const char *feedback_paths[] = {
		"data/operand_feedback.cfg",
		"data/operand_feedback_es.cfg"
	};
	SDL_Rect initial_english_hint_bounds = {0};
	for (size_t locale = 0;
	     locale < sizeof(feedback_paths) / sizeof(feedback_paths[0]); locale++) {
		assert(l10n_set_language(
			locale == 0 ? L10N_ENGLISH : L10N_SPANISH) == L10N_OK);
		feedback_header = tx_get_header_texture(TX_INS_FEEDBACK);
		assert(feedback_header != NULL);
		char error[512];
		of_repository_t *repository = of_load_file(
			feedback_paths[locale], error, sizeof(error));
		assert(repository != NULL && error[0] == '\0');
		for (size_t index = 0; index < of_definition_count(repository); index++) {
		const of_definition_t *definition = of_definition_at(repository, index);
		assert(definition != NULL);
		tx_text_box_options_t options = {
			.position = definition->box,
			.large_box = definition->large_box,
			.large_text = definition->large_text
		};
		assert(options.position == TX_CENTER_BOX);
		assert(options.large_box);
		assert(!options.large_text);
		assert(definition->header == TX_INS_FEEDBACK);
		SDL_Rect box;
		SDL_Rect content;
		int text_height = 0;
		assert(tx_get_text_box_rects(&options, &box, &content, &text_height));
		assert(box.w == 600 && box.h == 440);
		assert(box.x == (dm_get_logical_width() - box.w) / 2);
		assert(box.y == (dm_get_logical_height() - box.h) / 2);
		assert(box.x >= 0 && box.y >= 0);
		assert(box.x + box.w <= dm_get_logical_width());
		assert(box.y + box.h <= dm_get_logical_height());
		SDL_Rect header_box = dw_get_iface_header_box(box);
		int header_height = dw_get_h_iface_header_txt();
		int header_width = ax_get_texture_w_fit_h(
			header_height, feedback_header);
		assert(header_box.w > 0 && header_box.h > 0);
		assert(header_width > 0 && header_width <= header_box.w);
		int header_x = header_box.x + (header_box.w - header_width) / 2;
		int header_y = header_box.y + (header_box.h - header_height) / 2;
		assert(header_x >= header_box.x);
		assert(header_x + header_width <= header_box.x + header_box.w);
		assert(header_x * 2 + header_width == header_box.x * 2 + header_box.w ||
		       header_x * 2 + header_width + 1 == header_box.x * 2 + header_box.w);
		assert(header_y >= header_box.y);
		assert(header_y + header_height <= header_box.y + header_box.h);
		assert(text_height == ty_message_height());
		tx_text_layout_info_t layout = {0};
		tx_styled_text_t *message = tx_create_styled_text_box_message(
			&options, definition->text, &layout);
		assert(message != NULL);
		assert(!layout.overflowed);
		assert(layout.overflow_rows == 0);
		if (layout.required_rows > 7) {
			fprintf(stderr, "feedback layout locale %zu diagnostic %d: %d rows\n",
			        locale, definition->diagnostic_id, layout.required_rows);
			for (int row = 0; row < message->row_count; row++) {
				fprintf(stderr, "  %s\n", message->rows[row].test_text);
			}
		}
		assert(layout.required_rows <= 7);
		SDL_Rect hint_bounds;
		assert(tx_get_bottom_msg_bounds(
			&options, TX_MSG_CLICKANY, &hint_bounds));
		l10n_result_t hint = l10n_lookup_key(
			L10N_KEY_MESSAGE_CLICK_ANYWHERE);
		assert(hint.status == L10N_OK);
		assert_nonempty_valid_utf8(hint.text);
		assert(hint_bounds.w <= content.w);
		assert(hint_bounds.h <= text_height);
		if (locale == 0) initial_english_hint_bounds = hint_bounds;
		else {
			assert(hint_bounds.y == initial_english_hint_bounds.y);
			assert(hint_bounds.h == initial_english_hint_bounds.h);
		}
		int body_bottom = content.y +
			(content.h - message->row_count * text_height) / 2 +
			message->row_count * text_height;
		assert(body_bottom <= hint_bounds.y);
		char reconstructed[2048];
		assert(reconstruct_styled_rows(message, reconstructed,
		                               sizeof(reconstructed)));
		assert(strstr(reconstructed, "@warning") == NULL);
		assert(strstr(reconstructed, "@directive") == NULL);
		assert(strstr(reconstructed, "@syntax") == NULL);
		const char *expected_warning = NULL;
		switch (definition->diagnostic_id) {
		case CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE:
			expected_warning = locale == 0 ? "INVALID SOURCE OPERAND" :
				"OPERANDO DE ORIGEN INVÁLIDO";
			assert(strstr(reconstructed, "MOV [ob], rax") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION:
			expected_warning = locale == 0 ? "INVALID DESTINATION OPERAND" :
				"OPERANDO DE DESTINO INVÁLIDO";
			assert(strstr(reconstructed, "MOV rax, [ib]") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER:
			expected_warning = locale == 0 ? "COMBINATION NOT ALLOWED" :
				"COMBINACIÓN NO PERMITIDA";
			assert(strstr(reconstructed, "MOV rax, [ib]") != NULL);
			assert(strstr(reconstructed, "MOV [ob], rax") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC:
			expected_warning = locale == 0 ?
				"OPERAND COMBINATION NOT ALLOWED" :
				"COMBINACIÓN DE OPERANDOS NO PERMITIDA";
			break;
		default:
			assert(false);
		}
		assert(strstr(reconstructed, expected_warning) != NULL);
		bool found_warning = false;
		bool found_syntax = false;
		bool found_directive = false;
		bool found_body = false;
		for (int row = 0; row < message->row_count; row++) {
			assert(message->rows[row].rendered_width <= content.w);
			for (int fragment = 0;
			     fragment < message->rows[row].fragment_count; fragment++) {
				SDL_Color color = fragment_color(
					&message->rows[row].fragments[fragment]);
				found_body |= color.r == C_WHITE.r && color.g == C_WHITE.g &&
					color.b == C_WHITE.b;
				found_warning |= color.r == C_ORANGE.r &&
					color.g == C_ORANGE.g && color.b == C_ORANGE.b;
				found_syntax |= color.r == C_TERMINAL_GREEN.r &&
					color.g == C_TERMINAL_GREEN.g &&
					color.b == C_TERMINAL_GREEN.b;
				found_directive |= color.r == C_AMBER.r &&
					color.g == C_AMBER.g && color.b == C_AMBER.b;
			}
		}
		assert(found_body && found_warning && found_directive);
		assert(found_syntax == (strstr(definition->text, "@syntax") != NULL));
		if (definition->diagnostic_id ==
		    CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER) {
			assert(strstr(reconstructed, "MOV rax, [ib]") != NULL);
			assert(strstr(reconstructed, "MOV [ob], rax") != NULL);
		}
		SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
		assert(SDL_RenderClear(g_renderer) == 0);
		tx_draw_styled_text_box_message(&options, message, definition->header);
		assert_no_text_outside_content(content);
		tx_bottom_msg(&options, TX_MSG_CLICKANY);
		assert(definition->header == TX_INS_FEEDBACK);
		tx_free_styled_text(message);
		}
		of_destroy(repository);
	}
	SDL_Rect large_box = dw_get_iface_big_center_box();
	SDL_Rect header_box = dw_get_iface_header_box(large_box);
	int header_height = dw_get_h_iface_header_txt();
	int feedback_header_width = ax_get_texture_w_fit_h(
		header_height, feedback_header);
	SDL_Rect feedback_title_rect = {
		.x = header_box.x + (header_box.w - feedback_header_width) / 2,
		.y = header_box.y + (header_box.h - header_height) / 2,
		.w = feedback_header_width,
		.h = header_height
	};
	dw_draw_iface_box(large_box, feedback_header);
	assert(feedback_title_rect.x >= header_box.x);
	assert(feedback_title_rect.x + feedback_title_rect.w <=
	       header_box.x + header_box.w);
	tx_destroy_global_msgs();
	assert(tx_get_header_texture(TX_INS_FEEDBACK) == NULL);
	assert(tx_get_header_texture(TX_INS) == NULL);
	tx_destroy_global_msgs();
	tx_init_global_msgs();
	assert(tx_get_header_texture(TX_INS_FEEDBACK) != NULL);
	SDL_Rect feedback_box = dw_get_iface_big_center_box();
	SDL_Rect localized_header_box = dw_get_iface_header_box(feedback_box);
	int localized_header_height = dw_get_h_iface_header_txt();
	for (l10n_language_t language = L10N_ENGLISH;
	     language <= L10N_SPANISH; language++) {
		l10n_result_t label = l10n_lookup_key_for_language(
			language, L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING);
		assert(label.status == L10N_OK && label.text != NULL);
		texture_t *localized_header = dw_create_text_tex(label.text, C_GREY);
		assert(localized_header != NULL);
		int localized_width = ax_get_texture_w_fit_h(
			localized_header_height, localized_header);
		assert(localized_width > 0 && localized_width <= localized_header_box.w);
		dw_draw_iface_box(feedback_box, localized_header);
		dw_free_texture(localized_header);
	}
	assert(ifb_init("data/operand_feedback.cfg",
	                "data/operand_feedback_es.cfg"));
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id =
			CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION
	};
	assert(ifb_open(&diagnostic));
	assert(ifb_is_active());
	ifb_draw();
	tx_text_box_options_t feedback_options = {
		.position = TX_CENTER_BOX,
		.large_box = true,
		.large_text = false
	};
	SDL_Rect spanish_hint_bounds;
	assert(tx_get_bottom_msg_bounds(
		&feedback_options, TX_MSG_CLICKANY, &spanish_hint_bounds));
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(!ifb_update(false));
	assert(ifb_is_active());
	ifb_draw();
	SDL_Rect english_hint_bounds;
	assert(tx_get_bottom_msg_bounds(
		&feedback_options, TX_MSG_CLICKANY, &english_hint_bounds));
	assert(english_hint_bounds.w < spanish_hint_bounds.w);
	assert(ifb_is_active());
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(!ifb_update(false));
	assert(ifb_is_active());
	ifb_draw();
	assert(tx_get_bottom_msg_bounds(
		&feedback_options, TX_MSG_CLICKANY, &spanish_hint_bounds));
	assert(ifb_is_active());
	ifb_destroy();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_level_challenge_localization(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(lt_init("data/levels"));
	SDL_Rect stage_box = cw_get_stage_code_box();
	cw_set_code_box(stage_box);
	cw_set_scroll_box(stage_box);
	cw_reset_challenge_text_factory();

	assert(cw_set_challenge_level(12));
	char english_text[512];
	assert(reconstruct_styled_rows(g_challenge_text, english_text,
	                               sizeof(english_text)));
	assert_nonempty_valid_utf8(english_text);
	lt_level_text_t selected_text = {0};
	assert(lt_get(12, L10N_ENGLISH, &selected_text));
	assert(strcmp(english_text, selected_text.challenge) == 0);
	tx_styled_text_t *english_challenge = g_challenge_text;
	const code_program_t *program = cw_get_code_program();
	int challenge_level = cw_get_challenge_level_for_testing();

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	cw_set_challenge_text_factory(test_challenge_text_factory);
	fail_challenge_creation = true;
	int calls_before_failure = challenge_factory_calls;
	assert(!cw_refresh_challenge_text_for_testing());
	assert(g_challenge_text == english_challenge);
	assert(cw_get_challenge_level_for_testing() == challenge_level);
	assert(cw_get_code_program() == program);
	assert(challenge_factory_calls == calls_before_failure + 1);
	assert(cw_refresh_challenge_text_for_testing());
	assert(challenge_factory_calls == calls_before_failure + 1);

	fail_challenge_creation = false;
	cw_reset_challenge_text_factory();
	assert(cw_set_challenge_level(12));
	char spanish_text[512];
	assert(reconstruct_styled_rows(g_challenge_text, spanish_text,
	                               sizeof(spanish_text)));
	assert_nonempty_valid_utf8(spanish_text);
	assert(lt_get(12, L10N_SPANISH, &selected_text));
	assert(strcmp(spanish_text, selected_text.challenge) == 0);
	assert(test_protected_text_tokens_match(english_text, spanish_text));
	assert(cw_get_code_program() == program);

	const l10n_language_t languages[] = {L10N_ENGLISH, L10N_SPANISH};
	int maximum_rows[2] = {0};
	int text_height = ty_message_height();
	for (size_t language = 0;
	     language < sizeof(languages) / sizeof(languages[0]); language++) {
		assert(l10n_set_language(languages[language]) == L10N_OK);
		for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT;
		     level_id++) {
			lt_level_text_t english = {0};
			lt_level_text_t spanish = {0};
			assert(lt_get(level_id, L10N_ENGLISH, &english));
			assert(lt_get(level_id, L10N_SPANISH, &spanish));
			assert(test_protected_text_tokens_match(
			    english.challenge, spanish.challenge));
			assert(cw_set_challenge_level(level_id));
			char reconstructed[512];
			assert(reconstruct_styled_rows(g_challenge_text, reconstructed,
			                               sizeof(reconstructed)));
			assert_nonempty_valid_utf8(reconstructed);
			const char *expected = languages[language] == L10N_ENGLISH
			                           ? english.challenge : spanish.challenge;
			assert(strcmp(reconstructed, expected) == 0);
			assert(cw_get_challenge_level_for_testing() == level_id);
			SDL_Rect container = cw_get_stage_code_box();
			cw_set_scroll_box(container);
			SDL_Rect content = cw_get_text_box_rect();
			assert(content.w ==
			       container.w - 2 * um_padding_horizontal_with_border());
			assert(content.h == g_challenge_text->row_count * text_height);
			assert(content.x >= container.x && content.y >= container.y);
			assert((int64_t)content.x + content.w <=
			       (int64_t)container.x + container.w);
			assert((int64_t)content.y + content.h <=
			       (int64_t)container.y + container.h);
			for (int row = 0; row < g_challenge_text->row_count; row++) {
				assert(g_challenge_text->rows[row].rendered_width <=
				       content.w);
			}
			if (g_challenge_text->row_count > maximum_rows[language]) {
				maximum_rows[language] = g_challenge_text->row_count;
			}
		}
	}
	printf("Challenge maximum rows: English=%d Spanish=%d\n",
	       maximum_rows[L10N_ENGLISH], maximum_rows[L10N_SPANISH]);

	cw_set_challenge_text("");
	lt_shutdown();
	l10n_shutdown();
}

static bool load_tutorial_fixture_text(const char *text,
                                       const char *fixture_name)
{
	FILE *fixture = tmpfile();
	assert(fixture != NULL);
	size_t length = strlen(text);
	assert(fwrite(text, 1, length, fixture) == length);
	rewind(fixture);
	bool loaded =
	    tr_load_tutorial_stream_for_testing(fixture, fixture_name);
	assert(fclose(fixture) == 0);
	return loaded;
}

static bool load_tutorial_fixture_text_with_diagnostic(
	const char *text, const char *fixture_name,
	char *diagnostic, size_t diagnostic_size)
{
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved_stderr = dup(STDERR_FILENO);
	assert(saved_stderr >= 0);
	assert(dup2(fileno(capture), STDERR_FILENO) >= 0);
	bool loaded = load_tutorial_fixture_text(text, fixture_name);
	fflush(stderr);
	assert(dup2(saved_stderr, STDERR_FILENO) >= 0);
	close(saved_stderr);
	rewind(capture);
	size_t bytes_read = fread(diagnostic, 1, diagnostic_size - 1, capture);
	diagnostic[bytes_read] = '\0';
	fclose(capture);
	return loaded;
}

static bool load_tutorial_fixture_file(const char *path)
{
	FILE *fixture = fopen(path, "rb");
	assert(fixture != NULL);
	bool loaded = tr_load_tutorial_stream_for_testing(fixture, path);
	assert(fclose(fixture) == 0);
	return loaded;
}

static void review_click(trv_controller_t *controller, SDL_Rect rect)
{
	SDL_Event release = {0};
	release.type = SDL_MOUSEBUTTONDOWN;
	release.button.button = SDL_BUTTON_LEFT;
	release.button.state = SDL_PRESSED;
	release.button.x = rect.x + rect.w / 2;
	release.button.y = rect.y + rect.h / 2;
	ms_mouse_button_handler(release);
	assert(trv_update(controller));
	assert(!ms_left_pressed());
	trv_finish_frame(controller);
	ms_clear_mouse_values();
	release.type = SDL_MOUSEBUTTONUP;
	release.button.button = SDL_BUTTON_LEFT;
	release.button.state = SDL_RELEASED;
	release.button.x = rect.x + rect.w / 2;
	release.button.y = rect.y + rect.h / 2;
	ms_mouse_button_handler(release);
	assert(trv_update(controller));
	assert(trv_owns_frame(controller));
	assert(!ms_left_released());
}

static void assert_review_geometry(trv_controller_t *controller)
{
	SDL_Rect frame, body, previous, next, close;
	assert(trv_get_state_for_testing(
		controller, NULL, NULL, &frame, &body, &previous, &next, &close, NULL));
	SDL_Rect tutorial_box, tutorial_content;
	int text_height;
	assert(tx_get_text_box_rects(
		&g_options, &tutorial_box, &tutorial_content, &text_height));
	SDL_Rect content = dw_get_iface_content_box(frame);
	SDL_Rect button = bt_get_modal_button_size();
	int footer_minimum = 3 * button.w + 2 * 12 +
	                     tutorial_box.w - tutorial_content.w;
	int expected_width = tutorial_box.w > footer_minimum ?
	                     tutorial_box.w : footer_minimum;
	assert(dm_get_logical_width() == 1920 && dm_get_logical_height() == 1080);
	assert(frame.x == (dm_get_logical_width() - frame.w) / 2);
	assert(frame.y == (dm_get_logical_height() - frame.h) / 2);
	assert(body.w == tutorial_content.w && body.h == tutorial_content.h);
	assert(frame.w == expected_width);
	assert(frame.h == tutorial_box.h + text_height + button.h + 12 + 20);
	assert(body.x == content.x + (content.w - body.w) / 2);
	assert(body.y == content.y);
	const SDL_Rect buttons[] = {previous, close, next};
	for (size_t index = 0; index < 3; index++) {
		SDL_Rect rect = buttons[index];
		assert(rect.x >= content.x && rect.y >= content.y);
		assert(rect.x + rect.w <= content.x + content.w);
		assert(rect.y + rect.h <= content.y + content.h);
		assert(rect.w == button.w && rect.h == button.h);
		assert(!SDL_HasIntersection(&rect, &body));
		assert(rect.y >= body.y + body.h + 20 + text_height + 12);
		if (index > 0) {
			assert(rect.x >= buttons[index - 1].x +
			                 buttons[index - 1].w + 12);
		}
	}
}

static void assert_review_pointer_consumed(void)
{
	assert(!ms_left_pressed() && !ms_left_released());
	assert(!ms_right_pressed() && !ms_right_released());
	assert(!ms_chord_pressed() && !ms_chord_released());
	assert(ms_get_mouse_scroll_x() == 0 && ms_get_mouse_scroll_y() == 0);
}

static void test_review_pointer_capture(trv_controller_t *controller)
{
	ms_reset_mouse_values();
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.state = SDL_PRESSED;
	event.button.x = 1;
	event.button.y = 1;
	event.button.button = SDL_BUTTON_LEFT;
	ms_mouse_button_handler(event);
	event.button.button = SDL_BUTTON_RIGHT;
	ms_mouse_button_handler(event);
	assert(ms_left_pressed() && ms_right_pressed() && ms_chord_pressed());
	SDL_Event wheel = {.type = SDL_MOUSEWHEEL};
	wheel.wheel.x = 2;
	wheel.wheel.y = -3;
	ms_mouse_wheel_handler(wheel);
	assert(trv_update(controller));
	assert_review_pointer_consumed();
	ms_clear_mouse_values();
	event.type = SDL_MOUSEBUTTONUP;
	event.button.state = SDL_RELEASED;
	event.button.button = SDL_BUTTON_LEFT;
	ms_mouse_button_handler(event);
	event.button.button = SDL_BUTTON_RIGHT;
	ms_mouse_button_handler(event);
	assert(ms_left_released() && ms_right_released() && ms_chord_released());
	ms_mouse_wheel_handler(wheel);
	assert(trv_update(controller));
	assert_review_pointer_consumed();

	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.state = SDL_PRESSED;
	event.button.button = SDL_BUTTON_LEFT;
	ms_mouse_button_handler(event);
	event.button.button = SDL_BUTTON_RIGHT;
	ms_mouse_button_handler(event);
	assert(trv_update(controller));
	assert(trv_handle_escape(controller));
	assert(trv_owns_frame(controller));
	trv_finish_frame(controller);
	ms_clear_mouse_values();
	event.type = SDL_MOUSEBUTTONUP;
	event.button.state = SDL_RELEASED;
	event.button.button = SDL_BUTTON_LEFT;
	ms_mouse_button_handler(event);
	event.button.button = SDL_BUTTON_RIGHT;
	ms_mouse_button_handler(event);
	assert_review_pointer_consumed();
	assert(trv_open(controller));
}

static tx_styled_text_t *review_fixture_body_factory(
	const tx_text_box_options_t *options, const char *text,
	tx_text_layout_info_t *layout)
{
	(void)text;
	return tx_create_styled_text_box_message(
		options, "Review pagination fixture", layout);
}

static void test_tutorial_review_controller(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tr_set_tutorials_enabled(true);
	tr_set_text_factories_for_testing(review_fixture_body_factory, NULL);
	char fixture[8192];
	size_t used = 0;
	int written = snprintf(
		fixture, sizeof(fixture),
		"[tutorial]\nformat = 1\n[first_explanation]\n"
		"review = 1\npriority = 0\nwhen.code_size = 0\nheader = none\n"
		"text.en_begin\nFirst concept\n");
	assert(written > 0 && (size_t)written < sizeof(fixture));
	used = (size_t)written;
	for (int index = 0; index < 36; index++) {
		written = snprintf(fixture + used, sizeof(fixture) - used,
		                   "English explanation line %02d contains reusable information\n",
		                   index);
		assert(written > 0 && (size_t)written < sizeof(fixture) - used);
		used += (size_t)written;
	}
	written = snprintf(
		fixture + used, sizeof(fixture) - used,
		"text.en_end\ntext.es_begin\nPrimer concepto\n");
	assert(written > 0 && (size_t)written < sizeof(fixture) - used);
	used += (size_t)written;
	for (int index = 0; index < 36; index++) {
		written = snprintf(fixture + used, sizeof(fixture) - used,
		                   "Línea explicativa %02d contiene información reutilizable\n",
		                   index);
		assert(written > 0 && (size_t)written < sizeof(fixture) - used);
		used += (size_t)written;
	}
	written = snprintf(
		fixture + used, sizeof(fixture) - used,
		"text.es_end\n[second_explanation]\nreview = 1\n"
		"priority = 100\nwhen.code_size = 1\nheader = none\n"
		"text.en_begin\nSecond concept\ntext.en_end\n"
		"text.es_begin\nSegundo concepto\ntext.es_end\n");
	assert(written > 0 && (size_t)written < sizeof(fixture) - used);
	assert(load_tutorial_fixture_text(fixture, "review-controller-fixture"));
	tr_set_text_factories_for_testing(NULL, NULL);
	assert(tr_get_reviewable_step_count() == 2);
	const tutorial_step_t *first_step = tr_get_step(0);
	assert(first_step != NULL && first_step->active);
	cs_context_t first_context = {
		.code_size = 0, .held_instruction_id = -1
	};
	cs_context_t second_context = {
		.code_size = 1, .held_instruction_id = -1
	};
	assert(tr_update(&first_context) == first_step);

	trv_controller_t *controller = trv_create();
	assert(controller != NULL);
	assert(trv_open(controller));
	assert(trv_is_active(controller));
	assert(tr_is_review_suspended());
	assert(first_step->active);
	int page = -1;
	int total = -1;
	SDL_Rect frame = {0}, body = {0}, previous = {0}, next = {0}, close = {0};
	const tx_styled_text_t *current_body = NULL;
	assert(trv_get_state_for_testing(
		controller, &page, &total, &frame, &body, &previous, &next, &close,
		&current_body));
	assert(page == 0 && total >= 3);
	assert(frame.x == (dm_get_logical_width() - frame.w) / 2);
	assert(frame.y == (dm_get_logical_height() - frame.h) / 2);
	assert_review_geometry(controller);
	printf("Tutorial Review logical geometry: frame=%dx%d body=%dx%d\n",
	       frame.w, frame.h, body.w, body.h);
	assert(current_body != NULL);
	char rendered[4096];
	assert(reconstruct_styled_rows(
		current_body, rendered, sizeof(rendered)));
	assert(strstr(rendered, "First concept") != NULL);
	assert(current_body->row_count > body.h / ty_message_height());
	test_review_pointer_capture(controller);

	ms_reset_mouse_values();
	review_click(controller, previous);
	SDL_Event wheel = {0};
	wheel.type = SDL_MOUSEWHEEL;
	wheel.wheel.x = 1;
	wheel.wheel.y = 2;
	ms_mouse_wheel_handler(wheel);
	SDL_Event right_release = {0};
	right_release.type = SDL_MOUSEBUTTONUP;
	right_release.button.button = SDL_BUTTON_RIGHT;
	right_release.button.state = SDL_RELEASED;
	right_release.button.x = previous.x + previous.w / 2;
	right_release.button.y = previous.y + previous.h / 2;
	ms_mouse_button_handler(right_release);
	assert(trv_update(controller));
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == 0);
	assert(!ms_left_released());
	assert(!ms_right_released());
	assert(ms_get_mouse_scroll_x() == 0 && ms_get_mouse_scroll_y() == 0);

	for (int expected_page = 1; expected_page < total; expected_page++) {
		assert(trv_get_state_for_testing(
			controller, &page, &total, NULL, NULL, NULL, &next, NULL, NULL));
		review_click(controller, next);
		assert(trv_update(controller));
		assert(trv_get_state_for_testing(
			controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
		assert(page == expected_page);
	}
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, &current_body));
	assert(reconstruct_styled_rows(
		current_body, rendered, sizeof(rendered)));
	assert(strstr(rendered, "Second concept") != NULL);

	review_click(controller, previous);
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == total - 2);
	review_click(controller, next);
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == total - 1);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(trv_update(controller));
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, &current_body));
	assert(reconstruct_styled_rows(
		current_body, rendered, sizeof(rendered)));
	assert(strstr(rendered, "Segundo concepto") != NULL);

	assert(trv_handle_escape(controller));
	assert(!trv_is_active(controller));
	assert(trv_owns_frame(controller));
	assert(tr_is_review_suspended());
	assert(tr_update(&second_context) == first_step);
	trv_finish_frame(controller);
	assert(!tr_is_review_suspended());
	assert(tr_update(&second_context) == tr_get_step(1));
	assert(trv_open(controller));
	trv_finish_frame(controller);
	assert(!trv_owns_frame(controller));
	assert(tr_is_review_suspended());
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == 0);
	tr_set_tutorials_enabled(false);
	assert(trv_update(controller));
	assert(!trv_is_active(controller));
	trv_finish_frame(controller);
	assert(!trv_open(controller));
	tr_set_tutorials_enabled(true);
	trv_clear(controller);
	tr_clear();

	static const char one_page_fixture[] =
	    "[tutorial]\nformat = 1\n[single]\nreview = 1\nheader = none\n"
	    "text.en_begin\nSingle explanation\ntext.en_end\n"
	    "text.es_begin\nExplicación única\ntext.es_end\n";
	assert(load_tutorial_fixture_text(
	    one_page_fixture, "single-page-review-fixture"));
	assert(trv_open(controller));
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, &previous, &next, &close, NULL));
	assert(page == 0 && total == 1);
	review_click(controller, next);
	assert(trv_update(controller));
	assert(trv_get_state_for_testing(
		controller, &page, &total, NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == 0);
	review_click(controller, close);
	assert(trv_update(controller));
	assert(!trv_is_active(controller));
	assert(trv_owns_frame(controller));
	assert(!ms_left_pressed() && !ms_left_released());
	trv_finish_frame(controller);
	trv_destroy(&controller);
	assert(controller == NULL);
	SDL_Surface *original_screen = g_screen;
	SDL_Renderer *original_renderer = g_renderer;
	const SDL_Point outputs[] = {{1280, 720}, {1600, 900}};
	for (size_t index = 0; index < sizeof(outputs) / sizeof(outputs[0]); index++) {
		g_screen = SDL_CreateRGBSurfaceWithFormat(
			0, outputs[index].x, outputs[index].y, 32, SDL_PIXELFORMAT_RGBA32);
		assert(g_screen != NULL);
		g_renderer = SDL_CreateSoftwareRenderer(g_screen);
		assert(g_renderer != NULL);
		assert(SDL_RenderSetLogicalSize(g_renderer, dm_get_logical_width(),
		                               dm_get_logical_height()) == 0);
		controller = trv_create();
		assert(controller != NULL && trv_open(controller));
		assert_review_geometry(controller);
		trv_draw(controller);
		trv_destroy(&controller);
		SDL_DestroyRenderer(g_renderer);
		SDL_FreeSurface(g_screen);
	}
	g_screen = original_screen;
	g_renderer = original_renderer;
	tr_clear();
	l10n_shutdown();
	ms_reset_mouse_values();
}

static void test_adjacent_tutorial_text_parser(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	static const char prefix[] =
	    "[tutorial]\nformat = 1\n[fixture]\n"
	    "box = center\nheader = instruction\ndismiss = none\n"
	    "when.code_size = 2\neffects.delete_enabled = 0\n"
	    "arrow = operand_two\nhighlight = immediate,code_box\n"
	    "text.en_begin\n@syntax MOV rax, [ib]\n<br><br>\n"
	    "@directive Assign rax\ntext.en_end\n";
	static const char spanish[] =
	    "text.es_begin\n@syntax MOV rax, [ib]\n<br><br>\n"
	    "@directive Asigna rax\ntext.es_end\n";
	char fixture[2048];
	int length = snprintf(fixture, sizeof(fixture), "%s%s",
	                      prefix, spanish);
	assert(length > 0 && (size_t)length < sizeof(fixture));
	assert(load_tutorial_fixture_text(fixture, "bilingual-tutorial-fixture"));
	const tutorial_step_t *step = tr_get_named_step("fixture");
	assert(step != NULL);
	assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(step->localized_text[L10N_ENGLISH],
	              "@syntax MOV rax, [ib]\n<br><br>\n@directive Assign rax") == 0);
	assert(strcmp(step->localized_text[L10N_SPANISH],
	              "@syntax MOV rax, [ib]\n<br><br>\n@directive Asigna rax") == 0);
	assert(step->text_message != NULL);
	assert(!step->reviewable);
	assert(step->highlight_targets ==
	       (TUTORIAL_HIGHLIGHT_IMMEDIATES | TUTORIAL_HIGHLIGHT_CODE_BOX));

	static const char *const invalid_fixtures[] = {
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nEnglish\ntext.en_end\n",
		"[tutorial]\nformat = 1\n[fixture]\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nEnglish\ntext.en_end\n"
		"text.en_begin\nDuplicate\ntext.en_end\ntext.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nEnglish\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\ntext.es_begin\nDuplicate\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nEnglish\ntext.en_end\n"
		"text.fr_begin\nUnknown\ntext.fr_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\n@unknown text\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nwhen.code_size = 2\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nEnglish\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.en_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext.en_begin\nBad \xc3x\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\ntext_begin\nLegacy\ntext_end\n"
		"text.en_begin\nEnglish\ntext.en_end\ntext.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\nreview = 2\n"
		"text.en_begin\nEnglish\ntext.en_end\ntext.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\nreview = 1\nreview = 0\n"
		"text.en_begin\nEnglish\ntext.en_end\ntext.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\nreview = 1\n"
		"text.en_begin\nreview = 0\nEnglish\ntext.en_end\n"
		"text.es_begin\nSpanish\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\nreview = 1\n"
		"text.en_begin\n@directive Assign rax\ntext.en_end\n"
		"text.es_begin\n@directive Asigna rax\ntext.es_end\n",
		"[tutorial]\nformat = 1\n[fixture]\nreview = 1\n"
	};
	const tutorial_step_t *committed_step = step;
	for (size_t index = 0;
	     index < sizeof(invalid_fixtures) / sizeof(invalid_fixtures[0]);
	     index++) {
		assert(!load_tutorial_fixture_text(
		    invalid_fixtures[index], "invalid-bilingual-tutorial-fixture"));
		assert(tr_get_named_step("fixture") == committed_step);
		assert(committed_step->text_representation ==
		       TUTORIAL_TEXT_MULTILINGUAL);
	}
	static const char review_fixture[] =
	    "[tutorial]\nformat = 1\n[review]\nreview = 1\n"
	    "text.en_begin\nExplanation\n@directive Assign rax\ntext.en_end\n"
	    "text.es_begin\nExplicación\n@directive Asigna rax\ntext.es_end\n";
	assert(load_tutorial_fixture_text(
	    review_fixture, "reviewable-tutorial-fixture"));
	const tutorial_step_t *review_step = tr_get_step(0);
	assert(review_step != NULL && review_step->reviewable);
	assert(strcmp(tr_get_step_source_text(review_step, L10N_ENGLISH),
	              "Explanation\n@directive Assign rax") == 0);
	assert(strcmp(tr_get_step_source_text(review_step, L10N_SPANISH),
	              "Explicación\n@directive Asigna rax") == 0);
	static const char zero_flag_fixture[] =
	    "[tutorial]\nformat = 1\n[not_reviewable]\nreview = 0\n"
	    "text.en_begin\nExplanation\ntext.en_end\n"
	    "text.es_begin\nExplicación\ntext.es_end\n";
	assert(load_tutorial_fixture_text(
	    zero_flag_fixture, "not-reviewable-tutorial-fixture"));
	assert(!tr_get_step(0)->reviewable);

	static const char directive_heavy_text[] =
	    "First paragraph\n\n  @directive "
	    "A long operation phrase that would wrap into many fragments\n\n"
	    "@syntax MOV rax, [ib]\n@warning Constraint applies\n"
	    "Ordinary @ notation remains visible";
	char *filtered = NULL;
	assert(tx_filter_tutorial_review_text(directive_heavy_text, &filtered));
	assert(strcmp(filtered,
	              "First paragraph\n\n@syntax MOV rax, [ib]\n"
	              "@warning Constraint applies\n"
	              "Ordinary @ notation remains visible") == 0);
	free(filtered);
	const tx_styled_text_options_t review_options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = true,
		.exclude_directive_lines = true,
		.body_color = C_WHITE
	};
	tx_styled_text_t *review_message = tx_create_styled_text(
	    (SDL_Rect){.w = 240, .h = 280}, ty_message_height(),
	    directive_heavy_text, &review_options, NULL);
	assert(review_message != NULL);
	char review_rendered[512];
	assert(reconstruct_styled_rows(
	    review_message, review_rendered, sizeof(review_rendered)));
	assert(strstr(review_rendered, "long operation phrase") == NULL);
	assert(strstr(review_rendered, "MOV rax, [ib]") != NULL);
	assert(strstr(review_rendered, "Constraint applies") != NULL);
	assert(strstr(review_rendered, "Ordinary @ notation remains visible") != NULL);
	tx_free_styled_text(review_message);
	tr_clear();
	l10n_shutdown();
}

static void test_bilingual_tutorial_fixture_step(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	const tutorial_step_t *step = tr_get_named_step("fixture_select_source");
	assert(step != NULL && step->active);
	bool active_before = step->active;
	assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(step->localized_text[L10N_ENGLISH],
	              "@syntax MOV rax, rax\n\n"
	              "@directive Replace the source") == 0);
	assert(strcmp(step->localized_text[L10N_SPANISH],
	              "@syntax MOV rax, rax\n\n"
	              "@directive Reemplaza el origen") == 0);
	assert_nonempty_valid_utf8(step->localized_text[L10N_ENGLISH]);
	assert_nonempty_valid_utf8(step->localized_text[L10N_SPANISH]);
	assert_protected_tutorial_text(
	    step->localized_text[L10N_ENGLISH],
	    step->localized_text[L10N_SPANISH]);

	const code_program_t *program_before = cw_get_code_program();
	int code_size_before = step->when_code_size;
	int holding_before = step->when_holding;
	int operand_1_before = step->when_last_operand_1_id;
	int operand_2_before = step->when_last_operand_2_id;
	int line_state_before = step->when_last_line_state;
	int editable_before = step->effect_code_editable;
	int delete_before = step->effect_delete_enabled;
	int exception_before = step->effect_code_editable_exception;
	int arrow_before = step->arrow_ids[0];
	int arrow_count_before = step->arrow_count;
	int highlights_before = step->highlight_targets;
	tutorial_dismiss_t dismiss_before = step->dismiss;
	int step_count_before = tr_get_step_count();

	char rendered[512];
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strstr(rendered, "Replace the source") != NULL);
	tx_styled_text_t *english_presentation = step->text_message;
	tr_render_step("fixture_select_source");
	assert(step->text_message == english_presentation);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	const tutorial_step_t *translated_step = tr_get_named_step("fixture_review");
	assert(translated_step != NULL &&
	       translated_step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	tr_render_step("fixture_review");
	char translated_rendered[512];
	assert(reconstruct_styled_rows(translated_step->text_message,
	                               translated_rendered,
	                               sizeof(translated_rendered)));
	assert(strstr(translated_rendered, "Inspecciona la prueba") != NULL);

	tr_render_step("fixture_select_source");
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strstr(rendered, "Reemplaza el origen") != NULL);
	assert(step->text_revision == l10n_revision());

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	tr_render_step("fixture_select_source");
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strstr(rendered, "Replace the source") != NULL);

	assert(tr_get_named_step("fixture_select_source") == step);
	assert(step->active == active_before);
	assert(tr_get_step_count() == step_count_before);
	assert(step->when_code_size == code_size_before);
	assert(step->when_holding == holding_before);
	assert(step->when_last_operand_1_id == operand_1_before);
	assert(step->when_last_operand_2_id == operand_2_before);
	assert(step->when_last_line_state == line_state_before);
	assert(step->effect_code_editable == editable_before);
	assert(step->effect_delete_enabled == delete_before);
	assert(step->effect_code_editable_exception == exception_before);
	assert(step->arrow_count == arrow_count_before);
	assert(step->arrow_ids[0] == arrow_before);
	assert(step->highlight_targets == highlights_before);
	assert(step->dismiss == dismiss_before);
	assert(cw_get_code_program() == program_before);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void assert_same_tutorial_behavior(const tutorial_step_t *expected,
                                          const tutorial_step_t *actual)
{
	assert(strcmp(expected->name, actual->name) == 0);
#define ASSERT_TUTORIAL_FIELD(field) assert(expected->field == actual->field)
	ASSERT_TUTORIAL_FIELD(priority);
	ASSERT_TUTORIAL_FIELD(box);
	ASSERT_TUTORIAL_FIELD(large_box);
	ASSERT_TUTORIAL_FIELD(large_text);
	ASSERT_TUTORIAL_FIELD(header);
	ASSERT_TUTORIAL_FIELD(dismiss);
	ASSERT_TUTORIAL_FIELD(reviewable);
	ASSERT_TUTORIAL_FIELD(arrow_count);
	for (int index = 0; index < TUTORIAL_MAX_ARROWS; index++) {
		assert(expected->arrow_ids[index] == actual->arrow_ids[index]);
	}
	ASSERT_TUTORIAL_FIELD(when_code_size);
	ASSERT_TUTORIAL_FIELD(when_code_size_max);
	ASSERT_TUTORIAL_FIELD(when_holding);
	ASSERT_TUTORIAL_FIELD(when_held_instruction_id);
	ASSERT_TUTORIAL_FIELD(when_held_instruction_not_id);
	ASSERT_TUTORIAL_FIELD(when_operand_pending);
	ASSERT_TUTORIAL_FIELD(when_operand_1_pending);
	ASSERT_TUTORIAL_FIELD(when_operand_2_pending);
	ASSERT_TUTORIAL_FIELD(when_first_operand_1_id);
	ASSERT_TUTORIAL_FIELD(when_first_operand_2_id);
	ASSERT_TUTORIAL_FIELD(when_last_operand_1_id);
	ASSERT_TUTORIAL_FIELD(when_last_operand_2_id);
	ASSERT_TUTORIAL_FIELD(when_last_line_state);
	ASSERT_TUTORIAL_FIELD(when_code_sorted);
	ASSERT_TUTORIAL_FIELD(when_play_state);
	ASSERT_TUTORIAL_FIELD(when_won);
	ASSERT_TUTORIAL_FIELD(when_operation_flag);
	ASSERT_TUTORIAL_FIELD(when_operation_error);
	ASSERT_TUTORIAL_FIELD(effect_code_editable);
	ASSERT_TUTORIAL_FIELD(effect_code_editable_exception);
	ASSERT_TUTORIAL_FIELD(effect_buffer_selectable);
	ASSERT_TUTORIAL_FIELD(effect_register_selectable);
	ASSERT_TUTORIAL_FIELD(effect_arrange_enabled);
	ASSERT_TUTORIAL_FIELD(effect_delete_enabled);
	ASSERT_TUTORIAL_FIELD(highlight_targets);
	ASSERT_TUTORIAL_FIELD(highlight_instruction_mask);
	ASSERT_TUTORIAL_FIELD(active);
#undef ASSERT_TUTORIAL_FIELD
}

static void assert_nonempty_valid_utf8(const char *text)
{
	assert(text != NULL && text[0] != '\0');
	assert(u8_is_valid(text, strlen(text)));
}

static void assert_protected_tutorial_text(const char *english,
                                           const char *spanish)
{
	assert(test_protected_text_tokens_match(english, spanish));
}

static bool production_font_has_glyphs(const char *text)
{
	size_t length = strlen(text);
	if (!u8_is_valid(text, length)) return false;
	for (size_t offset = 0; offset < length;) {
		size_t next = 0;
		if (!u8_next_boundary(text, length, offset, &next)) return false;
		unsigned char first = (unsigned char)text[offset];
		uint32_t codepoint;
		if (next - offset == 1) {
			codepoint = first;
		} else {
			static const unsigned char masks[] = {0, 0, 0x1f, 0x0f, 0x07};
			if (next - offset > 4) return false;
			codepoint = first & masks[next - offset];
			for (size_t byte = offset + 1; byte < next; byte++) {
				codepoint = (codepoint << 6) |
				            ((unsigned char)text[byte] & 0x3f);
			}
		}
		if (codepoint != '\n' && codepoint != '\t' &&
		    TTF_GlyphIsProvided32(g_font, codepoint) == 0) {
			return false;
		}
		offset = next;
	}
	return true;
}

static void assert_production_font_glyphs(const char *text)
{
	assert(production_font_has_glyphs(text));
}

static bool validate_tutorial_step_layout(const char *path, int level_id,
                                          int index,
                                          const tutorial_step_t *step,
                                          FILE *diagnostic)
{
	tx_text_box_options_t options = tr_get_text_box_options_for_testing(step);
	bool has_hint = step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
	                step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE;
	SDL_Rect box;
	SDL_Rect content;
	SDL_Rect body;
	SDL_Rect footer = {0};
	int text_height = 0;
	if (!tx_get_text_box_rects(&options, &box, &content, &text_height) ||
	    text_height <= 0 ||
	    !tx_get_text_box_regions_for_testing(
	        &options, &body, has_hint ? &footer : NULL) ||
	    body.x < content.x || body.y < content.y ||
	    body.x + body.w > content.x + content.w ||
	    body.y + body.h > content.y + content.h) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, index, step, "text box geometry");
	}
	for (l10n_language_t language = L10N_ENGLISH;
	     language <= L10N_SPANISH; language++) {
		if (l10n_set_language(language) != L10N_OK) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "language selection");
		}
		if (step->header != TUTORIAL_HEADER_NONE) {
			texture_t *header = tx_get_header_texture(TX_NONE + step->header);
			SDL_Rect header_box = dw_get_iface_header_box(box);
			SDL_Rect header_text;
			if (header == NULL || header->texture == NULL ||
			    !dw_get_iface_header_text_rect(box, header, &header_text) ||
			    header_text.w <= 0 || header_text.h <= 0 ||
			    header_box.x < box.x || header_box.y < box.y ||
			    header_box.x + header_box.w > box.x + box.w ||
			    header_box.y + header_box.h > box.y + box.h) {
				return test_tutorial_validation_failure(
				    diagnostic, path, level_id, index, step, "header layout");
			}
		}
		const char *text = step->localized_text[language];
		if (!production_font_has_glyphs(text)) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "font glyphs");
		}
		tx_text_layout_info_t layout = {0};
		tx_styled_text_t *message =
		    tx_create_styled_text_box_message(&options, text, &layout);
		if (message == NULL) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "text layout");
		}
		bool fits = !layout.overflowed &&
		            message->row_count * text_height <= body.h;
		for (int row = 0; row < message->row_count; row++) {
			fits &= message->rows[row].rendered_width <= body.w;
		}
		if (has_hint) {
			SDL_Rect hint;
			texture_array_t *step_hint = step->text_representation ==
			        TUTORIAL_TEXT_MULTILINGUAL ?
			    tx_create_tutorial_dismiss_hint_for_language(language) :
			    NULL;
			bool hint_bounds_ok = step_hint != NULL ?
			    tx_get_bottom_msg_texture_bounds(&options, step_hint, &hint) :
			    tx_get_bottom_msg_bounds(&options, TX_MSG_CLICKANY, &hint);
			dw_free_texture_array(step_hint);
			if (!hint_bounds_ok) {
				fits = false;
			} else {
				double body_bottom = body.y +
				    (body.h + message->row_count * text_height) / 2.0;
				fits &= hint.x >= footer.x && hint.y >= footer.y &&
				        hint.x + hint.w <= footer.x + footer.w &&
				        hint.y + hint.h <= footer.y + footer.h &&
				        body_bottom <= body.y + body.h &&
				        body.y + body.h <= footer.y;
			}
		}
		if (!fits && diagnostic != NULL) {
			fprintf(diagnostic,
			        "%s step %s language %d: %d rows required, %d fit\n",
			        path, step->name, language, layout.required_rows,
			        layout.visible_rows);
		}
		tx_free_styled_text(message);
		if (!fits) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "text or hint layout");
		}
	}
	return true;
}

static bool validate_tutorial_review_layout(
	const char *path, int level_id, FILE *diagnostic)
{
	if (tr_get_reviewable_step_count() == 0) return true;
	bool valid = true;
	const tx_styled_text_options_t options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = true,
		.exclude_directive_lines = true,
		.body_color = C_WHITE
	};
	for (l10n_language_t language = L10N_ENGLISH;
	     valid && language <= L10N_SPANISH; language++) {
		assert(l10n_set_language(language) == L10N_OK);
		ms_reset_mouse_values();
		trv_controller_t *controller = trv_create();
		assert(controller != NULL);
		assert(trv_open(controller));
		assert_review_geometry(controller);
		int visited_pages = 0;
		int total_pages = 0;
		int checked_rows = 0;
		for (int index = 0; valid && index < tr_get_step_count(); index++) {
			const tutorial_step_t *step = tr_get_step(index);
			if (!step->reviewable) continue;
			SDL_Rect body;
			const tx_styled_text_t *actual;
			assert(trv_get_state_for_testing(
				controller, NULL, &total_pages, NULL, &body,
				NULL, NULL, NULL, &actual));
			tx_styled_text_t *expected = tx_create_styled_text_for_width(
				body.w, ty_message_height(),
				tr_get_step_source_text(step, language), &options);
			assert(expected != NULL);
			valid = actual->row_count == expected->row_count;
			int rows_per_page = body.h / ty_message_height();
			int covered_rows = 0;
			while (valid && covered_rows < expected->row_count) {
				int page;
				SDL_Rect next;
				const tx_styled_text_t *page_body;
				assert(trv_get_state_for_testing(
					controller, &page, NULL, NULL, NULL,
					NULL, &next, NULL, &page_body));
				valid = page == visited_pages && page_body == actual;
				int end_row = covered_rows + rows_per_page;
				if (end_row > expected->row_count) end_row = expected->row_count;
				for (int row = covered_rows; valid && row < end_row; row++) {
					valid = actual->rows[row].rendered_width <= body.w &&
					        strcmp(actual->rows[row].test_text,
					               expected->rows[row].test_text) == 0;
				}
				trv_draw(controller);
				checked_rows += end_row - covered_rows;
				covered_rows = end_row;
				visited_pages++;
				if (visited_pages < total_pages) review_click(controller, next);
			}
			tx_free_styled_text(expected);
			if (!valid) {
				test_tutorial_validation_failure(
					diagnostic, path, level_id, index, step, "review row coverage");
			}
		}
		valid &= visited_pages == total_pages;
		if (diagnostic != NULL) {
			fprintf(diagnostic,
			        "%s review language %d: %d rows across %d / %d pages\n",
			        path, language, checked_rows, visited_pages, total_pages);
		}
		trv_destroy(&controller);
	}
	ms_reset_mouse_values();
	return valid;
}

static bool validate_tutorial_file(const char *path, int level_id,
                                   const char *root, FILE *diagnostic);

typedef struct tutorial_level_availability_t {
	bool instructions[INSTRUCTION_MAX];
	bool registers[REG_MAX];
	bool instructions_set;
	bool registers_set;
	bool step_controls_enabled;
	bool step_controls_enabled_set;
	bool immediates_visible;
	bool immediates_visible_set;
} tutorial_level_availability_t;

static char *trim_level_config_value(char *value)
{
	while (isspace((unsigned char)*value)) value++;
	char *end = value + strlen(value);
	while (end > value && isspace((unsigned char)end[-1])) end--;
	*end = '\0';
	return value;
}

static int configured_instruction_id(const char *name)
{
	static const struct {
		const char *name;
		int id;
	} instructions[] = {
		{"MOV", MOV}, {"ADD", ADD}, {"LABEL", LABEL}, {"JMP", JMP},
		{"CMP", CMP}, {"JE", JE}, {"JNE", JNE}
	};
	for (size_t index = 0;
	     index < sizeof(instructions) / sizeof(instructions[0]); index++) {
		if (strcmp(name, instructions[index].name) == 0) {
			return instructions[index].id;
		}
	}
	return INVALID_INSTRUCTION;
}

static const char *configured_instruction_name(int id)
{
	switch (id) {
	case MOV: return "MOV";
	case ADD: return "ADD";
	case LABEL: return "LABEL";
	case JMP: return "JMP";
	case CMP: return "CMP";
	case JE: return "JE";
	case JNE: return "JNE";
	default: return "unknown";
	}
}

static int configured_register_id(const char *name)
{
	static const struct {
		const char *name;
		int id;
	} registers[] = {
		{"rax", RAX}, {"rbx", RBX}, {"rcx", RCX}, {"rdx", RDX}, {"rdi", RDI}
	};
	for (size_t index = 0;
	     index < sizeof(registers) / sizeof(registers[0]); index++) {
		if (strcmp(name, registers[index].name) == 0) {
			return registers[index].id;
		}
	}
	return INVALID_OPERAND;
}

static const char *configured_register_name(int id)
{
	switch (id) {
	case RAX: return "rax";
	case RBX: return "rbx";
	case RCX: return "rcx";
	case RDX: return "rdx";
	case RDI: return "rdi";
	default: return "unknown";
	}
}

static bool parse_tutorial_config_bool(const char *value, bool *parsed)
{
	if (strcmp(value, "true") == 0) {
		*parsed = true;
		return true;
	}
	if (strcmp(value, "false") == 0) {
		*parsed = false;
		return true;
	}
	return false;
}

static bool parse_tutorial_level_availability(
	const char *root, int level_id, tutorial_level_availability_t *availability,
	FILE *diagnostic)
{
	char path[512];
	int length = snprintf(path, sizeof(path), "%s/%02d/level.cfg",
	                      root, level_id);
	if (length < 0 || (size_t)length >= sizeof(path)) {
		if (diagnostic != NULL) {
			fprintf(diagnostic, "%s: level %d configuration path is too long\n",
			        root, level_id);
		}
		return false;
	}
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		if (diagnostic != NULL) {
			fprintf(diagnostic, "%s: level %d configuration could not be opened\n",
			        path, level_id);
		}
		return false;
	}

	memset(availability, 0, sizeof(*availability));
	bool selected = false;
	bool found = false;
	bool valid = true;
	char line[512];
	while (valid && fgets(line, sizeof(line), file) != NULL) {
		char *text = trim_level_config_value(line);
		if (*text == '\0' || *text == '#') continue;
		if (*text == '[') {
			int section_id = -1;
			selected = sscanf(text, "[level %d]", &section_id) == 1 &&
			           section_id == level_id;
			found |= selected;
			continue;
		}
		if (!selected) continue;
		char *equals = strchr(text, '=');
		if (equals == NULL) continue;
		*equals = '\0';
		char *key = trim_level_config_value(text);
		char *value = trim_level_config_value(equals + 1);
		if (strcmp(key, "instructions") == 0 ||
		    strcmp(key, "registers") == 0) {
			bool is_instruction = strcmp(key, "instructions") == 0;
			bool *available = is_instruction ? availability->instructions :
			                                      availability->registers;
			if (is_instruction) availability->instructions_set = true;
			else availability->registers_set = true;
			char *save = NULL;
			for (char *token = strtok_r(value, ",", &save);
			     valid && token != NULL;
			     token = strtok_r(NULL, ",", &save)) {
				token = trim_level_config_value(token);
				int id = is_instruction ? configured_instruction_id(token) :
				                         configured_register_id(token);
				int limit = is_instruction ? INSTRUCTION_MAX : REG_MAX;
				if (id <= (is_instruction ? INSTRUCTION_MIN : REG_MIN) ||
				    id >= limit) {
					if (diagnostic != NULL) {
						fprintf(diagnostic,
						        "%s: level %d has unknown %s '%s'\n",
						        path, level_id,
						        is_instruction ? "instruction" : "register",
						        token);
					}
					valid = false;
					break;
				}
				if (available[id]) {
					if (diagnostic != NULL) {
						fprintf(diagnostic,
						        "%s: level %d repeats %s '%s'\n",
						        path, level_id,
						        is_instruction ? "instruction" : "register",
						        token);
					}
					valid = false;
					break;
				}
				available[id] = true;
			}
		} else if (strcmp(key, "ui.step_controls_enabled") == 0) {
			availability->step_controls_enabled_set =
				parse_tutorial_config_bool(
					value, &availability->step_controls_enabled);
			if (!availability->step_controls_enabled_set) valid = false;
		} else if (strcmp(key, "ui.immediates_visible") == 0) {
			availability->immediates_visible_set =
				parse_tutorial_config_bool(
					value, &availability->immediates_visible);
			if (!availability->immediates_visible_set) valid = false;
		}
	}
	if (ferror(file)) valid = false;
	if (fclose(file) != 0) valid = false;

	if (valid && (!found || !availability->instructions_set ||
	              !availability->registers_set ||
	              !availability->step_controls_enabled_set ||
	              !availability->immediates_visible_set)) {
		valid = false;
	}
	if (!valid && diagnostic != NULL) {
		fprintf(diagnostic,
		        "%s: level %d has invalid or incomplete action availability\n",
		        path, level_id);
	}
	return valid;
}

static bool validate_tutorial_action_availability(
	const char *path, int level_id, int step_index,
	const tutorial_step_t *step,
	const tutorial_level_availability_t *availability, FILE *diagnostic)
{
	for (int instruction = INSTRUCTION_MIN + 1;
	     instruction < INSTRUCTION_MAX; instruction++) {
		if ((step->highlight_instruction_mask & (1 << instruction)) != 0 &&
		    !availability->instructions[instruction]) {
			if (diagnostic != NULL) {
				fprintf(diagnostic,
				        "%s (level %d, step %d \"%s\"): highlights unavailable "
				        "instruction %s\n",
				        path, level_id, step_index, step->name,
				        configured_instruction_name(instruction));
			}
			return false;
		}
	}
	if (step->when_held_instruction_id > INSTRUCTION_MIN &&
	    step->when_held_instruction_id < INSTRUCTION_MAX &&
	    /* Jump placement creates LABEL automatically; it is not roster content. */
	    step->when_held_instruction_id != LABEL &&
	    !availability->instructions[step->when_held_instruction_id]) {
		if (diagnostic != NULL) {
			fprintf(diagnostic,
			        "%s (level %d, step %d \"%s\"): requires unavailable "
			        "held instruction %s\n",
			        path, level_id, step_index, step->name,
			        configured_instruction_name(
				        step->when_held_instruction_id));
		}
		return false;
	}
	const int operand_ids[] = {
		step->when_first_operand_1_id, step->when_first_operand_2_id,
		step->when_last_operand_1_id, step->when_last_operand_2_id
	};
	for (size_t index = 0;
	     index < sizeof(operand_ids) / sizeof(operand_ids[0]); index++) {
		int operand_id = operand_ids[index];
		if (operand_id > REG_MIN && operand_id < REG_MAX &&
		    !availability->registers[operand_id]) {
			if (diagnostic != NULL) {
				fprintf(diagnostic,
				        "%s (level %d, step %d \"%s\"): references unavailable "
				        "register operand %s\n",
				        path, level_id, step_index, step->name,
				        configured_register_name(operand_id));
			}
			return false;
		}
	}
	bool requires_step_controls =
		(step->highlight_targets &
		 (TUTORIAL_HIGHLIGHT_STEP | TUTORIAL_HIGHLIGHT_FAST)) != 0;
	for (int index = 0; index < step->arrow_count; index++) {
		requires_step_controls |= step->arrow_ids[index] == AR_STEP ||
		                          step->arrow_ids[index] == AR_FAST;
	}
	if (requires_step_controls && !availability->step_controls_enabled) {
		if (diagnostic != NULL) {
			fprintf(diagnostic,
			        "%s (level %d, step %d \"%s\"): targets STEP/FAST controls "
			        "that are disabled by level.cfg\n",
			        path, level_id, step_index, step->name);
		}
		return false;
	}
	if ((step->highlight_targets & TUTORIAL_HIGHLIGHT_IMMEDIATES) != 0 &&
	    !availability->immediates_visible) {
		if (diagnostic != NULL) {
			fprintf(diagnostic,
			        "%s (level %d, step %d \"%s\"): highlights immediates that "
			        "are hidden by level.cfg\n",
			        path, level_id, step_index, step->name);
		}
		return false;
	}
	return true;
}

static bool validate_tutorial_file(const char *path, int level_id,
                                   const char *root, FILE *diagnostic)
{
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		if (diagnostic != NULL) fprintf(diagnostic, "%s: could not open tutorial\n", path);
		return false;
	}
	tr_clear();
	bool loaded = l10n_set_language(L10N_ENGLISH) == L10N_OK &&
	              tr_load_tutorial_stream_for_testing(file, path);
	if (fclose(file) != 0) {
		if (diagnostic != NULL) fprintf(diagnostic, "%s: close failed\n", path);
		loaded = false;
	}
	if (!loaded) {
		if (diagnostic != NULL) fprintf(diagnostic, "%s: tutorial load failed\n", path);
		tr_clear();
		return false;
	}
	tutorial_level_availability_t availability;
	bool valid = parse_tutorial_level_availability(
		root, level_id, &availability, diagnostic);
	for (int index = 0; valid && index < tr_get_step_count(); index++) {
		const tutorial_step_t *step = tr_get_step(index);
		valid = validate_production_step(
		    path, level_id, index, step, NULL, diagnostic);
		if (!valid) break;
		valid = validate_tutorial_action_availability(
		    path, level_id, index, step, &availability, diagnostic);
		if (!valid) break;
		for (int previous = 0; previous < index; previous++) {
			if (strcmp(tr_get_step(previous)->name, step->name) == 0) {
				valid = test_tutorial_validation_failure(
				    diagnostic, path, level_id, index, step, "duplicate step name");
				break;
			}
		}
		if (!valid) break;
		if (step->text_representation != TUTORIAL_TEXT_MULTILINGUAL ||
		    step->localized_text[L10N_ENGLISH] == NULL ||
		    step->localized_text[L10N_SPANISH] == NULL) {
			valid = test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "bilingual text");
			break;
		}
		const char *english = step->localized_text[L10N_ENGLISH];
		const char *spanish = step->localized_text[L10N_SPANISH];
		if (english[0] == '\0' || spanish[0] == '\0' ||
		    !u8_is_valid(english, strlen(english)) ||
		    !u8_is_valid(spanish, strlen(spanish))) {
			valid = test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step, "UTF-8 text");
			break;
		}
		if (!test_protected_text_tokens_match(english, spanish) ||
		    !test_tutorial_markup_matches(english, spanish)) {
			valid = test_tutorial_validation_failure(
			    diagnostic, path, level_id, index, step,
			    "protected tokens or authoring markup");
			break;
		}
		valid = validate_tutorial_step_layout(
		    path, level_id, index, step, diagnostic);
	}
	if (valid && level_id == 0) {
		valid = validate_tutorial_review_layout(path, level_id, diagnostic);
	}
	tr_clear();
	return valid;
}

static bool validate_tutorial_root(const char *root, FILE *diagnostic)
{
	struct stat status;
	if (stat(root, &status) != 0 || !S_ISDIR(status.st_mode)) {
		if (diagnostic != NULL) fprintf(diagnostic, "%s: invalid level directory\n", root);
		return false;
	}
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		char path[512];
		int length = snprintf(path, sizeof(path), "%s/%02d/tutorial.cfg",
		                      root, level_id);
		if (length < 0 || (size_t)length >= sizeof(path)) {
			if (diagnostic != NULL) fprintf(diagnostic, "%s: tutorial path too long\n", root);
			return false;
		}
		if (stat(path, &status) != 0) {
			if (errno == ENOENT) continue;
			if (diagnostic != NULL) fprintf(diagnostic, "%s: cannot inspect tutorial\n", path);
			return false;
		}
		if (!S_ISREG(status.st_mode)) {
			if (diagnostic != NULL) {
				fprintf(diagnostic, "%s: tutorial is not a regular file\n", path);
			}
			return false;
		}
		if (!validate_tutorial_file(path, level_id, root, diagnostic)) {
			return false;
		}
	}
	return true;
}

static void tutorial_fixture_path(char *path, size_t size, const char *root,
                                  int level_id, const char *filename)
{
	int length = snprintf(path, size, "%s/%02d/%s", root, level_id, filename);
	assert(length >= 0 && (size_t)length < size);
}

static void copy_tutorial_fixture_files(const char *root)
{
	static const char *const files[] = {"level.cfg", "tutorial.cfg"};
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		for (size_t index = 0; index < sizeof(files) / sizeof(files[0]); index++) {
			char source_path[128];
			char destination_path[160];
			tutorial_fixture_path(source_path, sizeof(source_path),
			                      "data/levels", level_id, files[index]);
			tutorial_fixture_path(destination_path, sizeof(destination_path),
			                      root, level_id, files[index]);
			struct stat status;
			if (stat(source_path, &status) != 0) {
				assert(index == 1 && errno == ENOENT);
				continue;
			}
			assert(S_ISREG(status.st_mode));
			size_t length = 0;
			char *contents = read_file(source_path, &length);
			write_file(destination_path, contents, length);
			free(contents);
		}
	}
}

static void remove_tutorial_fixture_root(char *root)
{
	static const char *const files[] = {
		"text.cfg", "level.cfg", "tutorial.cfg"
	};
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		for (size_t index = 0; index < sizeof(files) / sizeof(files[0]); index++) {
			char path[160];
			tutorial_fixture_path(path, sizeof(path), root, level_id, files[index]);
			if (unlink(path) != 0) assert(index == 2 && errno == ENOENT);
		}
		char directory[128];
		int length = snprintf(directory, sizeof(directory), "%s/%02d",
		                      root, level_id);
		assert(length >= 0 && (size_t)length < sizeof(directory));
		assert(rmdir(directory) == 0);
	}
	assert(rmdir(root) == 0);
	free(root);
}

static void replace_tutorial_fixture(const char *path, const char *needle,
                                     const char *replacement)
{
	size_t length = 0;
	char *source = read_file(path, &length);
	char *changed = replace_once(source, needle, replacement, &length);
	write_file(path, changed, length);
	free(changed);
	free(source);
}

static void assert_tutorial_mutation_rejected(const char *root, const char *path,
                                              const char *valid,
                                              const char *needle,
                                              const char *replacement)
{
	size_t length = 0;
	char *changed = replace_once(valid, needle, replacement, &length);
	write_file(path, changed, length);
	free(changed);
	assert(!validate_tutorial_root(root, NULL));
	write_file(path, valid, strlen(valid));
}

static bool validate_tutorial_root_with_diagnostic(
	const char *root, char *message, size_t message_size)
{
	assert(message != NULL && message_size > 0);
	FILE *diagnostic = tmpfile();
	assert(diagnostic != NULL);
	bool valid = validate_tutorial_root(root, diagnostic);
	assert(fflush(diagnostic) == 0);
	rewind(diagnostic);
	size_t bytes = fread(message, 1, message_size - 1, diagnostic);
	message[bytes] = '\0';
	assert(fclose(diagnostic) == 0);
	return valid;
}

static void test_tutorial_validator_boundaries(void)
{
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	const tutorial_step_t *step = tr_get_step(0);
	assert(validate_production_step("fixture", 0, 0, step, NULL, stderr));
	tutorial_step_t invalid = *step;
	invalid.box = (tutorial_box_t)(TUTORIAL_BOX_INSTRUCTION + 1);
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.header = (tutorial_header_t)(TUTORIAL_HEADER_INSTRUCTION + 1);
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.dismiss = (tutorial_dismiss_t)(TUTORIAL_DISMISS_OPERATION_ERROR + 1);
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.highlight_targets |= 1 << 20;
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.arrow_count = TUTORIAL_MAX_ARROWS + 1;
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.arrow_count = 1;
	invalid.arrow_ids[0] = ARROW_ID_COUNT;
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	invalid.name[0] = '\0';
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	invalid = *step;
	memset(invalid.name, 'x', sizeof(invalid.name));
	assert(!validate_production_step("fixture", 0, 0, &invalid, NULL, NULL));
	tr_clear();
}

static void test_tutorial_mutation_regressions(void)
{
	static const char step_controls_tutorial[] =
	    "[tutorial]\nformat = 1\n[fixture_controls]\n"
	    "highlight = step,fast\n"
	    "text.en_begin\nControls are available\ntext.en_end\n"
	    "text.es_begin\nControles disponibles\ntext.es_end\n";
	char *root = create_fixture_root();
	copy_tutorial_fixture_files(root);
	assert(validate_tutorial_root(root, stderr));
	char tutorial_config_path[160];
	tutorial_fixture_path(tutorial_config_path, sizeof(tutorial_config_path),
	                      root, 4, "tutorial.cfg");
	write_file(tutorial_config_path, step_controls_tutorial,
	           sizeof(step_controls_tutorial) - 1);
	assert(validate_tutorial_root(root, NULL));
	char level_config_path[160];
	tutorial_fixture_path(level_config_path, sizeof(level_config_path),
	                      root, 0, "level.cfg");
	size_t level_config_length = 0;
	char *level_config = read_file(level_config_path, &level_config_length);
	size_t changed_length = 0;
	char *changed_config = replace_once(
		level_config, "instructions = MOV", "instructions = MOV, ADD",
		&changed_length);
	write_file(level_config_path, changed_config, changed_length);
	free(changed_config);
	assert(validate_tutorial_root(root, NULL));
	write_file(level_config_path, level_config, level_config_length);

	changed_config = replace_once(
		level_config, "instructions = MOV", "instructions = ADD",
		&changed_length);
	write_file(level_config_path, changed_config, changed_length);
	free(changed_config);
	char diagnostic[1024];
	assert(!validate_tutorial_root_with_diagnostic(
		root, diagnostic, sizeof(diagnostic)));
	assert(strstr(diagnostic, "highlights unavailable instruction") != NULL);
	assert(strstr(diagnostic, "level 0") != NULL);
	write_file(level_config_path, level_config, level_config_length);
	free(level_config);

	tutorial_fixture_path(level_config_path, sizeof(level_config_path),
	                      root, 1, "level.cfg");
	level_config = read_file(level_config_path, &level_config_length);
	changed_config = replace_once(
		level_config, "registers = rax", "registers = rbx",
		&changed_length);
	write_file(level_config_path, changed_config, changed_length);
	free(changed_config);
	assert(!validate_tutorial_root_with_diagnostic(
		root, diagnostic, sizeof(diagnostic)));
	assert(strstr(diagnostic, "unavailable register operand") != NULL);
	write_file(level_config_path, level_config, level_config_length);
	free(level_config);

	tutorial_fixture_path(level_config_path, sizeof(level_config_path),
	                      root, 4, "level.cfg");
	level_config = read_file(level_config_path, &level_config_length);
	changed_config = replace_once(
		level_config, "ui.step_controls_enabled = true",
		"ui.step_controls_enabled = false", &changed_length);
	write_file(level_config_path, changed_config, changed_length);
	free(changed_config);
	assert(!validate_tutorial_root_with_diagnostic(
		root, diagnostic, sizeof(diagnostic)));
	assert(strstr(diagnostic, "targets STEP/FAST controls") != NULL);
	write_file(level_config_path, level_config, level_config_length);
	free(level_config);

	tutorial_fixture_path(level_config_path, sizeof(level_config_path),
	                      root, 10, "level.cfg");
	level_config = read_file(level_config_path, &level_config_length);
	changed_config = replace_once(
		level_config, "ui.immediates_visible = true",
		"ui.immediates_visible = false", &changed_length);
	write_file(level_config_path, changed_config, changed_length);
	free(changed_config);
	assert(!validate_tutorial_root_with_diagnostic(
		root, diagnostic, sizeof(diagnostic)));
	assert(strstr(diagnostic, "highlights immediates that are hidden") != NULL);
	write_file(level_config_path, level_config, level_config_length);
	free(level_config);

	char path[160];
	tutorial_fixture_path(path, sizeof(path), root, 0, "tutorial.cfg");
	size_t length = 0;
	char *fixture = read_file("tests/fixtures/tutorial_engine/selection.cfg",
	                          &length);
	write_file(path, fixture, length);
	free(fixture);

	replace_tutorial_fixture(path, "[fixture_welcome]", "[fixture_renamed]");
	fixture = read_file(path, &length);
	char *removed = strstr(fixture, "\n[fixture_review]\n");
	assert(removed != NULL);
	char *next = strstr(removed + 1, "\n[");
	assert(next != NULL);
	memmove(removed, next, strlen(next) + 1);
	write_file(path, fixture, strlen(fixture));
	free(fixture);
	FILE *file = fopen(path, "ab");
	assert(file != NULL);
	static const char added_step[] =
	    "\n[fixture_added]\nbox = center\nbox_size = large\n"
	    "header = none\ndismiss = none\n"
	    "text.en_begin\n@syntax JMP destination\ntext.en_end\n"
	    "text.es_begin\n@syntax JMP destino\ntext.es_end\n";
	assert(fwrite(added_step, 1, sizeof(added_step) - 1, file) ==
	       sizeof(added_step) - 1);
	assert(fclose(file) == 0);
	assert(validate_tutorial_root(root, stderr));

	replace_tutorial_fixture(path, "Replace the source", "Choose an operand");
	replace_tutorial_fixture(path, "Reemplaza el origen", "Elige un operando");
	assert(validate_tutorial_root(root, stderr));
	char *valid = read_file(path, &length);
	assert_tutorial_mutation_rejected(
	    root, path, valid, "@syntax MOV rax, [ib]\n@warning Revisa",
	    "@syntax MOV rax, [entrada]\n@warning Revisa");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "@syntax MOV rax, [ib]\n@warning Revisa",
	    "@syntax MUEVE rax, [ib]\n@warning Revisa");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "arrow = operand_two", "arrow = nonexistent");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "highlight = code_box", "highlight = nonexistent");
	assert_tutorial_mutation_rejected(
	    root, path, valid,
	    "text.es_begin\n@syntax JMP destino\ntext.es_end\n", "");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "[fixture_added]", "[fixture_renamed]");
	assert_tutorial_mutation_rejected(
	    root, path, valid,
	    "@directive Inspecciona la secuencia\n@syntax MOV rax, [ib]",
	    "@syntax MOV rax, [ib]\n@directive Inspecciona la secuencia");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "@syntax MOV rax, [ib]\n@warning Revisa",
	    "@syntax MOV [ib], rax\n@warning Revisa");
	assert_tutorial_mutation_rejected(
	    root, path, valid, "Prueba sencilla",
	    "linea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\n"
	    "linea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea\nlinea");
	assert(validate_tutorial_root(root, stderr));
	free(valid);
	remove_tutorial_fixture_root(root);
}

static void test_tutorial_production_layout(void)
{
	tx_init_global_msgs();
	for (l10n_language_t language = L10N_ENGLISH;
	     language <= L10N_SPANISH; language++) {
		const l10n_key_t hint_keys[] = {
			L10N_KEY_MESSAGE_CLICK_TO_CONTINUE,
			L10N_KEY_MESSAGE_CLICK_ANYWHERE
		};
		for (size_t key = 0; key < sizeof(hint_keys) / sizeof(hint_keys[0]);
		     key++) {
			l10n_result_t hint =
			    l10n_lookup_key_for_language(language, hint_keys[key]);
			assert(hint.status == L10N_OK && hint.text != NULL);
			assert_production_font_glyphs(hint.text);
		}
	}
	const char *root = getenv("TEST_TUTORIAL_LEVELS_ROOT");
	if (root == NULL) root = "data/levels";
	assert(validate_tutorial_root(root, stderr));
	test_tutorial_mutation_regressions();
	tr_clear();
	tx_destroy_global_msgs();
}

static void test_spanish_tutorial_fixture_styles(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/styles.cfg"));
	struct {
		const char *step_name;
		const char *prefix;
		SDL_Color color;
	} cases[] = {
		{"fixture_directive", "@directive ", C_AMBER},
		{"fixture_path", "@syntax [ib]", C_TERMINAL_GREEN},
		{"fixture_warning", "@warning ", C_ORANGE},
		{"fixture_jump", "@syntax JMP", C_TERMINAL_GREEN},
		{"fixture_jump", "@directive Toma JMP", C_AMBER},
		{"fixture_add", "@syntax ADD", C_TERMINAL_GREEN},
		{"fixture_plain", "Prueba sencilla", C_WHITE},
		{"fixture_directive", "@directive Inspecciona", C_AMBER},
		{"fixture_copy", "@directive Duplica", C_AMBER},
		{"fixture_copy", "@syntax MOV [ob], rax", C_TERMINAL_GREEN}
	};
	for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		const tutorial_step_t *step = tr_get_named_step(cases[index].step_name);
		assert(step != NULL);
		const char *text = strstr(step->localized_text[L10N_SPANISH],
		                          cases[index].prefix);
		assert(text != NULL);
		tx_styled_text_t *message = create_message(text);
		assert(message->rows[0].fragment_count > 0);
		assert(strchr(message->rows[0].test_text, '@') == NULL);
		SDL_Color color = fragment_color(&message->rows[0].fragments[0]);
		assert(color.r == cases[index].color.r &&
		       color.g == cases[index].color.g &&
		       color.b == cases[index].color.b);
		tx_free_styled_text(message);
	}
	tr_clear();
	l10n_shutdown();
}

static int tutorial_body_factory_calls;
static int tutorial_hint_factory_calls;
static int tutorial_hint_failure_call;
static bool fail_tutorial_body;
static bool fail_tutorial_hint;
static bool overflow_tutorial_body;
static tx_text_layout_info_t tutorial_body_layout;
static unsigned int header_factory_calls;
static char header_factory_texts[16][128];
static const char *fail_header_factory_text;

static tx_styled_text_t *test_tutorial_body_factory(
	const tx_text_box_options_t *options, const char *text,
	tx_text_layout_info_t *layout)
{
	tutorial_body_factory_calls++;
	if (fail_tutorial_body) return NULL;
	const char *candidate_text = text;
	char oversized_text[4096] = "";
	if (overflow_tutorial_body) {
		for (int index = 0; index < 60; index++) {
			strcat(oversized_text, "Overflow candidate tutorial content ");
		}
		candidate_text = oversized_text;
	}
	tx_styled_text_t *message =
	    tx_create_styled_text_box_message(options, candidate_text, layout);
	if (layout != NULL) tutorial_body_layout = *layout;
	return message;
}

static texture_array_t *test_tutorial_hint_factory(l10n_language_t language)
{
	tutorial_hint_factory_calls++;
	if (fail_tutorial_hint ||
	    tutorial_hint_factory_calls == tutorial_hint_failure_call) {
		return NULL;
	}
	return tx_create_tutorial_dismiss_hint_for_language(language);
}

static texture_t *test_header_texture_factory(const char *text, SDL_Color color)
{
	header_factory_calls++;
	if (header_factory_calls <=
	    sizeof(header_factory_texts) / sizeof(header_factory_texts[0])) {
		snprintf(header_factory_texts[header_factory_calls - 1],
		         sizeof(header_factory_texts[0]), "%s", text);
	}
	if (fail_header_factory_text != NULL &&
	    strcmp(text, fail_header_factory_text) == 0) {
		return NULL;
	}
	return dw_create_text_tex(text, color);
}

static void reset_header_factory_log(void)
{
	header_factory_calls = 0;
	memset(header_factory_texts, 0, sizeof(header_factory_texts));
}

static void reset_tutorial_factories(void)
{
	tr_set_text_factories_for_testing(NULL, NULL);
	tutorial_body_factory_calls = 0;
	tutorial_hint_factory_calls = 0;
	tutorial_hint_failure_call = 0;
	fail_tutorial_body = false;
	fail_tutorial_hint = false;
	overflow_tutorial_body = false;
	tutorial_body_layout = (tx_text_layout_info_t){0};
}

static void test_localized_shared_headers(void)
{
	static const int header_ids[] = {
		TX_SYSMES, TX_SYSNOT, TX_SYSWAR, TX_INS, TX_INS_FEEDBACK
	};
	static const char *const labels[2][5] = {
		{
			"SYSTEM MESSAGE", "SYSTEM NOTICE", "SYSTEM WARNING",
			"INSTRUCTION", "INSTRUCTION FEEDBACK"
		},
		{
			"MENSAJE DEL SISTEMA", "AVISO DEL SISTEMA",
			"ADVERTENCIA DEL SISTEMA", "INSTRUCCIÓN", "RETROALIMENTACIÓN"
		}
	};
	tx_set_header_texture_factory_for_testing(test_header_texture_factory);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	SDL_Rect boxes[2 * TX_BOX_MAX] = {{0}};
	size_t box_count = 0;
	for (int position = TX_BOX_MIN; position < TX_BOX_MAX; position++) {
		for (int large = 0; large <= 1; large++) {
			tx_text_box_options_t options = {
				.position = position,
				.large_box = large != 0,
				.large_text = false
			};
			SDL_Rect box;
			if (tx_get_text_box_rects(&options, &box, NULL, NULL)) {
				assert(box_count < sizeof(boxes) / sizeof(boxes[0]));
				boxes[box_count++] = box;
			}
		}
	}
	assert(box_count >= 2);

	for (l10n_language_t language = L10N_ENGLISH;
	     language <= L10N_SPANISH; language++) {
		assert(l10n_set_language(language) == L10N_OK);
		for (size_t index = 0; index < sizeof(header_ids) / sizeof(header_ids[0]);
		     index++) {
			reset_header_factory_log();
			texture_t *header = tx_create_header_texture_for_language(
				header_ids[index], language);
			assert(header != NULL && header->texture != NULL);
			assert(header_factory_calls == 1);
			assert(strcmp(header_factory_texts[0], labels[language][index]) == 0);
			assert_production_font_glyphs(labels[language][index]);
			for (size_t box_index = 0; box_index < box_count; box_index++) {
				SDL_Rect header_box = dw_get_iface_header_box(boxes[box_index]);
				SDL_Rect text_rect;
				assert(header_box.w > 0);
				assert(dw_get_iface_header_text_rect(
					boxes[box_index], header, &text_rect));
				assert(text_rect.w > 0 && text_rect.h > 0);
				assert(text_rect.x >= header_box.x);
				assert(text_rect.x + text_rect.w <=
				       header_box.x + header_box.w);
				assert(text_rect.y >= header_box.y);
				assert(text_rect.y + text_rect.h <=
				       header_box.y + header_box.h);
			}
			dw_free_texture(header);
		}
		reset_header_factory_log();
		assert(tx_create_header_texture_for_language(TX_NONE, language) == NULL);
		assert(tx_create_header_texture_for_language(-1, language) == NULL);
		assert(tx_create_header_texture_for_language(
			TX_INS_FEEDBACK + 1, language) == NULL);
		assert(header_factory_calls == 0);
	}

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	reset_header_factory_log();
	tx_init_global_msgs();
	assert(header_factory_calls == 5);
	for (size_t index = 0; index < 5; index++) {
		assert(strcmp(header_factory_texts[index], labels[L10N_SPANISH][index]) == 0);
	}
	assert(tx_get_header_texture(TX_NONE) == NULL);
	assert(tx_get_header_texture(-1) == NULL);
	assert(tx_get_header_texture(TX_INS_FEEDBACK + 1) == NULL);
	texture_t *spanish_headers[5];
	for (size_t index = 0; index < 5; index++) {
		spanish_headers[index] = tx_get_header_texture(header_ids[index]);
		assert(spanish_headers[index] != NULL);
	}
	unsigned int calls = header_factory_calls;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(tx_get_header_texture(TX_INS) == spanish_headers[3]);
	assert(header_factory_calls == calls);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	reset_header_factory_log();
	assert(tx_get_header_texture(TX_INS) != NULL);
	assert(header_factory_calls == 5);
	for (size_t index = 0; index < 5; index++) {
		assert(strcmp(header_factory_texts[index], labels[L10N_ENGLISH][index]) == 0);
	}
	texture_t *english_headers[5];
	for (size_t index = 0; index < 5; index++) {
		english_headers[index] = tx_get_header_texture(header_ids[index]);
		assert(english_headers[index] != NULL);
	}

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	reset_header_factory_log();
	fail_header_factory_text = "INSTRUCCIÓN";
	assert(!tx_refresh_global_msgs(false));
	for (size_t index = 0; index < 5; index++) {
		assert(tx_get_header_texture(header_ids[index]) == english_headers[index]);
	}
	unsigned int failed_calls = header_factory_calls;
	assert(failed_calls == 4);
	fail_header_factory_text = NULL;
	assert(!tx_refresh_global_msgs(false));
	assert(header_factory_calls == failed_calls);
	assert(tx_refresh_global_msgs(true));
	assert(header_factory_calls == failed_calls + 5);
	for (size_t index = 0; index < 5; index++) {
		assert(tx_get_header_texture(header_ids[index]) != NULL);
	}

	tx_destroy_global_msgs();
	fail_header_factory_text = "INSTRUCCIÓN";
	tx_init_global_msgs();
	assert(tx_get_header_texture(TX_INS) == NULL);
	fail_header_factory_text = NULL;
	tx_init_global_msgs();
	assert(tx_get_header_texture(TX_INS) != NULL);
	tx_destroy_global_msgs();
	l10n_shutdown();
	tx_set_header_texture_factory_for_testing(NULL);
	reset_header_factory_log();
}

static void assert_selected_tutorial_text(const tutorial_step_t *step,
                                          l10n_language_t language)
{
	tx_text_box_options_t options = tr_get_text_box_options_for_testing(step);
	tx_styled_text_t *expected = tx_create_styled_text_box_message(
	    &options, step->localized_text[language], NULL);
	assert(expected != NULL && step->text_message != NULL);
	assert(step->text_language == language);
	assert(step->text_message->row_count == expected->row_count);
	for (int row = 0; row < expected->row_count; row++) {
		assert(strcmp(step->text_message->rows[row].test_text,
		              expected->rows[row].test_text) == 0);
		assert(step->text_message->rows[row].rendered_width ==
		       expected->rows[row].rendered_width);
		assert(step->text_message->rows[row].fragment_count ==
		       expected->rows[row].fragment_count);
	}
	bool needs_hint = step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
	                  step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE;
	assert((step->text_dismiss_hint != NULL) == needs_hint);
	assert((step->header != TUTORIAL_HEADER_NONE) ==
	       (step->text_header != NULL));
	tx_free_styled_text(expected);
}

static void test_tutorial_without_localization_then_init(void)
{
	assert(l10n_revision() == 0);
	ms_init_mouse();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	const tutorial_step_t *step = tr_get_named_step("fixture_welcome");
	assert(step != NULL && step->text_message != NULL);
	assert(step->text_dismiss_hint == NULL);
	tr_render_step("fixture_welcome");
	assert(step->text_dismiss_hint == NULL);

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	tr_render_step("fixture_welcome");
	assert(step->text_revision == l10n_revision());
	assert_selected_tutorial_text(step, L10N_ENGLISH);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_all_tutorial_language_selection(void)
{
	static const char *const fixtures[] = {
		"tests/fixtures/tutorial_engine/selection.cfg",
		"tests/fixtures/tutorial_engine/edit.cfg",
		"tests/fixtures/tutorial_engine/copy.cfg",
		"tests/fixtures/tutorial_engine/overview.cfg",
		"tests/fixtures/tutorial_engine/guidance.cfg",
		"tests/fixtures/tutorial_engine/styles.cfg"
	};
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	for (size_t fixture = 0; fixture < sizeof(fixtures) / sizeof(fixtures[0]);
	     fixture++) {
		reset_tutorial_factories();
		assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
		assert(load_tutorial_fixture_file(fixtures[fixture]));
		int count = tr_get_step_count();
		const char *first_name = tr_get_step(0)->name;
		unsigned int parse_count = tr_get_parse_count_for_testing();
		tr_set_text_factories_for_testing(
		    test_tutorial_body_factory, test_tutorial_hint_factory);
		for (int index = 0; index < count; index++) {
			const tutorial_step_t *step = tr_get_step(index);
			tutorial_step_t behavior = *step;
			const char *english = step->localized_text[L10N_ENGLISH];
			const char *spanish = step->localized_text[L10N_SPANISH];
			assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
			tr_render_step(step->name);
			assert_selected_tutorial_text(step, L10N_ENGLISH);
			assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
			tr_render_step(step->name);
			assert(step->text_revision == l10n_revision());
			assert_selected_tutorial_text(step, L10N_SPANISH);

			uint64_t revision = l10n_revision();
			tx_styled_text_t *body = step->text_message;
			texture_array_t *hint = step->text_dismiss_hint;
			int body_calls = tutorial_body_factory_calls;
			int hint_calls = tutorial_hint_factory_calls;
			assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
			assert(l10n_revision() == revision);
			tr_render_step(step->name);
			assert(step->text_message == body);
			assert(step->text_dismiss_hint == hint);
			assert(tutorial_body_factory_calls == body_calls);
			assert(tutorial_hint_factory_calls == hint_calls);

			assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
			tr_render_step(step->name);
			assert_selected_tutorial_text(step, L10N_ENGLISH);
			assert_same_tutorial_behavior(&behavior, step);
			assert(tr_get_step_count() == count);
			assert(tr_get_parse_count_for_testing() == parse_count);
			assert(tr_get_named_step(step->name) == step);
			assert(step->localized_text[L10N_ENGLISH] == english);
			assert(step->localized_text[L10N_SPANISH] == spanish);
			if (index == 0) {
				tr_deactivate(step->name);
			} else {
				assert(!tr_is_active(first_name));
			}
		}
	}
	reset_tutorial_factories();
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_optional_tutorial_step_enablement(void)
{
	static const char enabled_steps[] =
	    "[tutorial]\nformat = 1\n"
	    "[default_step]\nwhen.code_size = 0\n"
	    "text.en_begin\nDefault explanation\ntext.en_end\n"
	    "text.es_begin\nExplicación predeterminada\ntext.es_end\n"
	    "[disabled_step]\nenabled = 0\npriority = 100\nreview = 1\n"
	    "text.en_begin\nDisabled explanation\ntext.en_end\n"
	    "text.es_begin\nExplicación desactivada\ntext.es_end\n"
	    "[explicit_step]\nenabled = 1\npriority = 1\nwhen.code_size = 0\n"
	    "text.en_begin\nEnabled explanation\ntext.en_end\n"
	    "text.es_begin\nExplicación activada\ntext.es_end\n";
	static const char invalid_value[] =
	    "[tutorial]\nformat = 1\n[invalid]\nenabled = true\n";
	static const char duplicate_value[] =
	    "[tutorial]\nformat = 1\n[duplicate]\nenabled = 1\nenabled = 0\n";
	static const char unknown_property[] =
	    "[tutorial]\nformat = 1\n[unknown]\nenable = 0\n";
	static const char unknown_condition[] =
	    "[tutorial]\nformat = 1\n[unknown]\nwhen.code_szie = 1\n";
	static const char unknown_effect[] =
	    "[tutorial]\nformat = 1\n[unknown]\neffects.code_editble = 0\n";
	static const char unknown_bare_property[] =
	    "[tutorial]\nformat = 1\n[unknown]\nnot_a_property\n";
	static const char all_disabled[] =
	    "[tutorial]\nformat = 1\n[first]\nenabled = 0\n"
	    "text_begin\nrax = 5\nDisabled\ntext_end\n"
	    "[second]\nenabled = 0\ntext_begin\nDisabled\ntext_end\n";

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	reset_tutorial_factories();
	tr_set_text_factories_for_testing(test_tutorial_body_factory,
	                                  test_tutorial_hint_factory);
	assert(load_tutorial_fixture_text(enabled_steps, "enabled-steps"));
	assert(tr_get_step_count() == 2);
	assert(tr_get_named_step("default_step") != NULL);
	assert(tr_get_named_step("explicit_step") != NULL);
	assert(tr_get_named_step("disabled_step") == NULL);
	assert(tr_get_reviewable_step_count() == 0);
	assert(tutorial_body_factory_calls == 2);
	const tutorial_step_t *committed_step =
	    tr_get_named_step("explicit_step");
	assert(committed_step != NULL);

	cs_context_t context = {.code_size = 0};
	assert(tr_get_matching_step(&context) == committed_step);

	assert(!load_tutorial_fixture_text(invalid_value, "invalid-enabled"));
	assert(tr_get_named_step("explicit_step") == committed_step);
	assert(!load_tutorial_fixture_text(duplicate_value, "duplicate-enabled"));
	assert(tr_get_named_step("explicit_step") == committed_step);
	char diagnostic[1024];
	assert(!load_tutorial_fixture_text_with_diagnostic(
	    unknown_property, "unknown-property-fixture",
	    diagnostic, sizeof(diagnostic)));
	assert(strstr(diagnostic, "unknown-property-fixture") != NULL);
	assert(strstr(diagnostic, "step 'unknown'") != NULL);
	assert(strstr(diagnostic, "enable") != NULL);
	assert(tr_get_named_step("explicit_step") == committed_step);
	assert(!load_tutorial_fixture_text_with_diagnostic(
	    unknown_condition, "unknown-condition-fixture",
	    diagnostic, sizeof(diagnostic)));
	assert(tr_get_named_step("explicit_step") == committed_step);
	assert(!load_tutorial_fixture_text_with_diagnostic(
	    unknown_effect, "unknown-effect-fixture",
	    diagnostic, sizeof(diagnostic)));
	assert(tr_get_named_step("explicit_step") == committed_step);
	assert(!load_tutorial_fixture_text_with_diagnostic(
	    unknown_bare_property, "unknown-bare-property-fixture",
	    diagnostic, sizeof(diagnostic)));
	assert(tr_get_named_step("explicit_step") == committed_step);
	assert(load_tutorial_fixture_text(all_disabled, "all-disabled"));
	assert(tr_get_step_count() == 0);

	tr_clear();
	reset_tutorial_factories();
	l10n_shutdown();
}

static void render_current_tutorial_on_black(void)
{
	assert(SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255) == 0);
	assert(SDL_RenderClear(g_renderer) == 0);
	tr_render_current();
}

static void render_tutorial_step_on_black(const char *name)
{
	assert(SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255) == 0);
	assert(SDL_RenderClear(g_renderer) == 0);
	tr_render_step(name);
}

static void render_tutorial_step_with_diagnostic(
	const char *name, char *diagnostic, size_t diagnostic_size)
{
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved_stderr = dup(STDERR_FILENO);
	assert(saved_stderr >= 0);
	assert(dup2(fileno(capture), STDERR_FILENO) >= 0);
	render_tutorial_step_on_black(name);
	fflush(stderr);
	assert(dup2(saved_stderr, STDERR_FILENO) >= 0);
	close(saved_stderr);
	rewind(capture);
	size_t bytes_read = fread(diagnostic, 1, diagnostic_size - 1, capture);
	diagnostic[bytes_read] = '\0';
	fclose(capture);
}

static unsigned char *capture_tutorial_area(SDL_Rect area)
{
	assert(area.w > 0 && area.h > 0 && area.x >= 0 && area.y >= 0);
	assert(area.x + area.w <= g_screen->w);
	assert(area.y + area.h <= g_screen->h);
	size_t pitch = (size_t)area.w * 4;
	unsigned char *pixels = malloc(pitch * (size_t)area.h);
	assert(pixels != NULL);
	assert(SDL_RenderReadPixels(g_renderer, &area, SDL_PIXELFORMAT_RGBA32,
	                            pixels, (int)pitch) == 0);
	return pixels;
}

static void test_transactional_tutorial_refresh(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	const tutorial_step_t *step = tr_get_named_step("fixture_review");
	assert(step != NULL);
	tr_deactivate("fixture_welcome");
	cs_context_t context = {.code_size = 0, .held_instruction_id = -1};
	assert(tr_update(&context) == step);
	tx_text_box_options_t options = tr_get_text_box_options_for_testing(step);
	SDL_Rect box;
	SDL_Rect hint_bounds;
	assert(tx_get_text_box_rects(&options, &box, NULL, NULL));
	assert(tx_get_bottom_msg_bounds(&options, TX_MSG_CLICKANY, &hint_bounds));
	SDL_Rect hint_area = {
		.x = box.x, .y = hint_bounds.y, .w = box.w, .h = hint_bounds.h
	};
	render_current_tutorial_on_black();
	unsigned char *english_pixels = capture_tutorial_area(hint_area);
	size_t pixel_bytes = (size_t)hint_area.w * (size_t)hint_area.h * 4;

	reset_tutorial_factories();
	tr_set_text_factories_for_testing(
	    test_tutorial_body_factory, test_tutorial_hint_factory);
	tutorial_hint_failure_call = 2;
	tx_styled_text_t *committed_body = step->text_message;
	texture_array_t *committed_hint = step->text_dismiss_hint;
	assert(!load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	assert(tutorial_body_factory_calls == 2);
	assert(tutorial_hint_factory_calls == 2);
	assert(tr_get_named_step("fixture_review") == step);
	assert(step->text_message == committed_body);
	assert(step->text_dismiss_hint == committed_hint);
	assert(!tr_is_active("fixture_welcome"));
	unsigned int parse_count = tr_get_parse_count_for_testing();
	tutorial_hint_failure_call = 0;

	uint64_t english_revision = step->text_revision;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(tx_refresh_global_msgs(false));
	fail_tutorial_body = true;
	int body_calls = tutorial_body_factory_calls;
	int hint_calls = tutorial_hint_factory_calls;
	render_current_tutorial_on_black();
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(step->text_message == committed_body);
	assert(step->text_dismiss_hint == committed_hint);
	assert(step->text_revision == english_revision);
	assert(step->text_failed_revision == l10n_revision());
	unsigned char *failed_pixels = capture_tutorial_area(hint_area);
	assert(memcmp(english_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	render_current_tutorial_on_black();
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);

	fail_tutorial_body = false;
	assert(tr_update(NULL) == NULL);
	assert(tr_update(&context) == step);
	render_current_tutorial_on_black();
	assert(step->text_revision == l10n_revision());
	assert_selected_tutorial_text(step, L10N_SPANISH);
	committed_body = step->text_message;
	committed_hint = step->text_dismiss_hint;
	uint64_t spanish_revision = step->text_revision;
	unsigned char *spanish_pixels = capture_tutorial_area(hint_area);
	assert(memcmp(english_pixels, spanish_pixels, pixel_bytes) != 0);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(tx_refresh_global_msgs(false));
	fail_tutorial_hint = true;
	body_calls = tutorial_body_factory_calls;
	hint_calls = tutorial_hint_factory_calls;
	render_current_tutorial_on_black();
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(step->text_message == committed_body);
	assert(step->text_dismiss_hint == committed_hint);
	assert(step->text_revision == spanish_revision);
	assert(step->text_failed_revision == l10n_revision());
	failed_pixels = capture_tutorial_area(hint_area);
	assert(memcmp(spanish_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	render_current_tutorial_on_black();
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);

	fail_tutorial_hint = false;
	assert(tr_update(NULL) == NULL);
	assert(tr_update(&context) == step);
	render_current_tutorial_on_black();
	assert(step->text_revision == l10n_revision());
	assert_selected_tutorial_text(step, L10N_ENGLISH);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	fail_tutorial_hint = true;
	render_current_tutorial_on_black();
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_failed_revision == l10n_revision());
	assert(tr_get_parse_count_for_testing() == parse_count);

	free(english_pixels);
	free(spanish_pixels);
	tr_clear();
	tr_clear();
	reset_tutorial_factories();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_transactional_tutorial_overflow_refresh(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/overview.cfg"));
	const tutorial_step_t *step = tr_get_named_step("fixture_overview");
	assert(step != NULL && step->text_representation ==
	       TUTORIAL_TEXT_MULTILINGUAL);
	assert(step->text_message != NULL && step->text_header != NULL &&
	       step->text_dismiss_hint != NULL);
	reset_tutorial_factories();
	tr_set_text_factories_for_testing(
		test_tutorial_body_factory, test_tutorial_hint_factory);
	tx_set_header_texture_factory_for_testing(test_header_texture_factory);
	tr_reset_presentation_free_counts_for_testing();

	tx_styled_text_t *installed_message = step->text_message;
	texture_t *installed_header = step->text_header;
	texture_array_t *installed_hint = step->text_dismiss_hint;
	uint64_t installed_revision = step->text_revision;
	l10n_language_t installed_language = step->text_language;
	assert(installed_language == L10N_ENGLISH);
	tx_text_box_options_t options = tr_get_text_box_options_for_testing(step);
	SDL_Rect box;
	assert(tx_get_text_box_rects(&options, &box, NULL, NULL));
	render_tutorial_step_on_black(step->name);
	unsigned char *installed_pixels = capture_tutorial_area(box);
	size_t pixel_bytes = (size_t)box.w * (size_t)box.h * 4;

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	overflow_tutorial_body = true;
	char diagnostic[512];
	render_tutorial_step_with_diagnostic(
		step->name, diagnostic, sizeof(diagnostic));
	assert(tutorial_body_layout.overflowed);
	assert(tutorial_body_layout.required_rows >
	       tutorial_body_layout.visible_rows);
	assert(tutorial_body_layout.overflow_rows > 0);
	assert(strstr(diagnostic, "fixture_overview") != NULL);
	assert(strstr(diagnostic, "(es)") != NULL);
	char expected_detail[96];
	snprintf(expected_detail, sizeof(expected_detail), "requires %d rows",
	         tutorial_body_layout.required_rows);
	assert(strstr(diagnostic, expected_detail) != NULL);
	snprintf(expected_detail, sizeof(expected_detail), "box supports %d",
	         tutorial_body_layout.visible_rows);
	assert(strstr(diagnostic, expected_detail) != NULL);
	snprintf(expected_detail, sizeof(expected_detail), "overflow is %d row%s",
	         tutorial_body_layout.overflow_rows,
	         tutorial_body_layout.overflow_rows == 1 ? "" : "s");
	assert(strstr(diagnostic, expected_detail) != NULL);
	assert(strstr(diagnostic, "candidate rejected") != NULL);
	assert(strstr(diagnostic, "clipped") == NULL);

	assert(step->text_message == installed_message);
	assert(step->text_header == installed_header);
	assert(step->text_dismiss_hint == installed_hint);
	assert(step->text_revision == installed_revision);
	assert(step->text_language == installed_language);
	assert(step->text_failed_revision == l10n_revision());
	unsigned char *failed_pixels = capture_tutorial_area(box);
	assert(memcmp(installed_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	tr_presentation_free_counts_t frees =
		tr_get_presentation_free_counts_for_testing();
	assert(frees.messages == 1 && frees.headers == 1 && frees.hints == 1);

	int body_calls = tutorial_body_factory_calls;
	int hint_calls = tutorial_hint_factory_calls;
	unsigned int header_calls = header_factory_calls;
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls);
	assert(tutorial_hint_factory_calls == hint_calls);
	assert(header_factory_calls == header_calls);
	frees = tr_get_presentation_free_counts_for_testing();
	assert(frees.messages == 1 && frees.headers == 1 && frees.hints == 1);
	assert(step->text_message == installed_message);
	assert(step->text_header == installed_header);
	assert(step->text_dismiss_hint == installed_hint);

	overflow_tutorial_body = false;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(header_factory_calls == header_calls + 1);
	assert(step->text_message != installed_message);
	assert(step->text_header != installed_header);
	assert(step->text_dismiss_hint != installed_hint);
	assert(step->text_revision == l10n_revision());
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_failed_revision == 0);
	frees = tr_get_presentation_free_counts_for_testing();
	assert(frees.messages == 2 && frees.headers == 2 && frees.hints == 2);

	free(installed_pixels);
	tr_clear();

	reset_tutorial_factories();
	tr_set_text_factories_for_testing(
		test_tutorial_body_factory, test_tutorial_hint_factory);
	overflow_tutorial_body = true;
	tr_reset_presentation_free_counts_for_testing();
	assert(!load_tutorial_fixture_file(
		"tests/fixtures/tutorial_engine/overview.cfg"));
	assert(tr_get_step_count() == 0);
	assert(tr_get_named_step("fixture_welcome") == NULL);
	frees = tr_get_presentation_free_counts_for_testing();
	assert(frees.messages == 1 && frees.headers == 1 && frees.hints == 1);
	body_calls = tutorial_body_factory_calls;
	hint_calls = tutorial_hint_factory_calls;
	header_calls = header_factory_calls;
	tr_render_step("fixture_welcome");
	assert(tutorial_body_factory_calls == body_calls);
	assert(tutorial_hint_factory_calls == hint_calls);
	assert(header_factory_calls == header_calls);
	frees = tr_get_presentation_free_counts_for_testing();
	assert(frees.messages == 1 && frees.headers == 1 && frees.hints == 1);

	reset_tutorial_factories();
	tx_set_header_texture_factory_for_testing(NULL);
	reset_header_factory_log();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_transactional_tutorial_header_refresh(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/overview.cfg"));
	const tutorial_step_t *step = tr_get_named_step("fixture_overview");
	assert(step != NULL && step->text_representation ==
	       TUTORIAL_TEXT_MULTILINGUAL);
	assert(step->header == TUTORIAL_HEADER_INSTRUCTION);
	assert(step->text_message != NULL && step->text_header != NULL &&
	       step->text_dismiss_hint != NULL);
	reset_tutorial_factories();
	tr_set_text_factories_for_testing(
		test_tutorial_body_factory, test_tutorial_hint_factory);
	tx_set_header_texture_factory_for_testing(test_header_texture_factory);

	tutorial_step_t behavior = *step;
	unsigned int parse_count = tr_get_parse_count_for_testing();
	tx_text_box_options_t options = tr_get_text_box_options_for_testing(step);
	SDL_Rect box;
	assert(tx_get_text_box_rects(&options, &box, NULL, NULL));
	render_tutorial_step_on_black(step->name);
	unsigned char *english_pixels = capture_tutorial_area(box);
	size_t pixel_bytes = (size_t)box.w * (size_t)box.h * 4;
	assert_selected_tutorial_text(step, L10N_ENGLISH);
	char body[512];
	assert(reconstruct_styled_rows(step->text_message, body, sizeof(body)));
	assert(strstr(body, "Inspect the fixture") != NULL);

	tx_styled_text_t *english_body = step->text_message;
	texture_t *english_header = step->text_header;
	texture_array_t *english_hint = step->text_dismiss_hint;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	fail_header_factory_text = "INSTRUCCIÓN";
	reset_header_factory_log();
	int body_calls = tutorial_body_factory_calls;
	int hint_calls = tutorial_hint_factory_calls;
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(header_factory_calls == 1);
	assert(strcmp(header_factory_texts[0], "INSTRUCCIÓN") == 0);
	assert(step->text_message == english_body);
	assert(step->text_header == english_header);
	assert(step->text_dismiss_hint == english_hint);
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_failed_revision == l10n_revision());
	unsigned char *failed_pixels = capture_tutorial_area(box);
	assert(memcmp(english_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	fail_header_factory_text = NULL;
	body_calls = tutorial_body_factory_calls;
	hint_calls = tutorial_hint_factory_calls;
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls);
	assert(tutorial_hint_factory_calls == hint_calls);
	assert(header_factory_calls == 1);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);
	assert(step->text_revision == l10n_revision());
	assert(step->text_message != NULL);
	assert(step->text_header != NULL);
	assert(step->text_dismiss_hint != NULL);
	assert_same_tutorial_behavior(&behavior, step);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	reset_header_factory_log();
	render_tutorial_step_on_black(step->name);
	assert_selected_tutorial_text(step, L10N_SPANISH);
	assert(header_factory_calls == 1);
	assert(strcmp(header_factory_texts[0], "INSTRUCCIÓN") == 0);
	char spanish_body[512];
	assert(reconstruct_styled_rows(
		step->text_message, spanish_body, sizeof(spanish_body)));
	assert(strstr(spanish_body, "Inspecciona la prueba") != NULL);
	assert_same_tutorial_behavior(&behavior, step);

	unsigned char *spanish_pixels = capture_tutorial_area(box);
	assert(memcmp(english_pixels, spanish_pixels, pixel_bytes) != 0);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);
	assert_selected_tutorial_text(step, L10N_ENGLISH);
	english_body = step->text_message;
	english_header = step->text_header;
	english_hint = step->text_dismiss_hint;

	fail_tutorial_body = true;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	reset_header_factory_log();
	body_calls = tutorial_body_factory_calls;
	hint_calls = tutorial_hint_factory_calls;
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(header_factory_calls == 1);
	assert(strcmp(header_factory_texts[0], "INSTRUCCIÓN") == 0);
	assert(step->text_message == english_body);
	assert(step->text_header == english_header);
	assert(step->text_dismiss_hint == english_hint);
	failed_pixels = capture_tutorial_area(box);
	assert(memcmp(english_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	fail_tutorial_body = false;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);

	fail_tutorial_hint = true;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	reset_header_factory_log();
	body_calls = tutorial_body_factory_calls;
	hint_calls = tutorial_hint_factory_calls;
	render_tutorial_step_on_black(step->name);
	assert(tutorial_body_factory_calls == body_calls + 1);
	assert(tutorial_hint_factory_calls == hint_calls + 1);
	assert(header_factory_calls == 1);
	assert(strcmp(header_factory_texts[0], "INSTRUCCIÓN") == 0);
	assert(step->text_language == L10N_ENGLISH);
	failed_pixels = capture_tutorial_area(box);
	assert(memcmp(english_pixels, failed_pixels, pixel_bytes) == 0);
	free(failed_pixels);
	fail_tutorial_hint = false;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	render_tutorial_step_on_black(step->name);
	assert_selected_tutorial_text(step, L10N_SPANISH);
	assert_same_tutorial_behavior(&behavior, step);
	assert(tr_get_parse_count_for_testing() == parse_count);

	free(english_pixels);
	free(spanish_pixels);
	tr_clear();
	reset_tutorial_factories();
	tx_set_header_texture_factory_for_testing(NULL);
	reset_header_factory_log();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_missing_tutorial_hint_translation(void)
{
	char spanish_path[] = "/tmp/tutorial-hint-localization-XXXXXX";
	int descriptor = mkstemp(spanish_path);
	assert(descriptor >= 0);
	FILE *catalog = fdopen(descriptor, "wb");
	assert(catalog != NULL);
	assert(fputs("language.english = Ingles\n", catalog) >= 0);
	assert(fclose(catalog) == 0);
	assert(l10n_init("data/locales/en.cfg", spanish_path) == L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	tr_deactivate("fixture_welcome");
	cs_context_t context = {.code_size = 0, .held_instruction_id = -1};
	const tutorial_step_t *step = tr_update(&context);
	assert(step != NULL && strcmp(step->name, "fixture_review") == 0);
	tx_styled_text_t *body = step->text_message;
	texture_array_t *hint = step->text_dismiss_hint;
	uint64_t english_revision = step->text_revision;
	unsigned int parse_count = tr_get_parse_count_for_testing();
	assert(body != NULL && hint != NULL);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_lookup_key_for_language(
	           L10N_SPANISH, L10N_KEY_MESSAGE_CLICK_TO_CONTINUE).status ==
	       L10N_FALLBACK);
	assert(tx_refresh_global_msgs(false));
	render_current_tutorial_on_black();
	assert(step->text_message == body && step->text_dismiss_hint == hint);
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_revision == english_revision);
	assert(step->text_failed_revision == l10n_revision());
	assert(tr_get_parse_count_for_testing() == parse_count);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	render_current_tutorial_on_black();
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_revision == l10n_revision());
	assert(step->text_failed_revision == 0);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
	assert(unlink(spanish_path) == 0);
}

static void test_legacy_tutorial_fixture_stays_english(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	static const char fixture[] =
	    "[tutorial]\nformat = 1\n[legacy_fixture]\n"
	    "box = center\nheader = instruction\ndismiss = none\n"
	    "text_begin\nFIXTURE LEGACY TEXT\ntext_end\n";
	assert(load_tutorial_fixture_text(fixture, "legacy-text-language-test"));
	const tutorial_step_t *step = tr_get_named_step("legacy_fixture");
	assert(step != NULL && step->text_representation == TUTORIAL_TEXT_LEGACY);
	assert(step->text_header == NULL);
	assert(step->text_dismiss_hint == NULL);
	tr_render_step(step->name);
	texture_t *spanish_header =
		tx_get_header_texture(TX_NONE + step->header);
	assert(spanish_header != NULL);
	char rendered[512];
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strcmp(rendered, "FIXTURE LEGACY TEXT") == 0);
	assert(step->text_language == L10N_ENGLISH);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	tr_render_step(step->name);
	texture_t *english_header =
		tx_get_header_texture(TX_NONE + step->header);
	assert(english_header != NULL);
	assert(step->text_language == L10N_ENGLISH);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	tr_render_step(step->name);
	assert(tx_get_header_texture(TX_NONE + step->header) != NULL);
	assert(step->text_language == L10N_ENGLISH);
	assert(step->text_header == NULL);
	assert(step->text_dismiss_hint == NULL);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static btn_t *test_tutorial_code_button(const char *text, int row, int column)
{
	texture_t *texture = dw_create_text_tex(text, C_WHITE);
	assert(texture != NULL);
	SDL_Rect rect = cl_get_code_button_size();
	rect.x = 100 + column * rect.w;
	rect.y = 100 + row * rect.h;
	btn_t *button = bt_create_btn(rect, texture);
	assert(button != NULL);
	return button;
}

static code_line_t *test_tutorial_code_line(int first, int second, int row)
{
	instruction_t *instruction = cl_create_instruction(
	    MOV, test_tutorial_code_button("MOV", row, 0));
	assert(instruction != NULL);
	code_line_t *line = cl_create_code_line(instruction);
	assert(line != NULL);
	line->op1 = cl_create_operand(
	    first, test_tutorial_code_button(get_operand_text(first), row, 1));
	line->op2 = cl_create_operand(
	    second, test_tutorial_code_button(get_operand_text(second), row, 2));
	assert(line->op1 != NULL && line->op2 != NULL);
	line->state = COMPLETE;
	return line;
}

static void assert_same_rect(SDL_Rect expected, SDL_Rect actual)
{
	assert(expected.x == actual.x && expected.y == actual.y &&
	       expected.w == actual.w && expected.h == actual.h);
}

static void assert_same_value_box(vb_value_box_t expected, vb_value_box_t actual)
{
	assert(expected.value == actual.value && expected.type == actual.type);
	assert(expected.visible_box == actual.visible_box);
	assert(expected.t == actual.t);
	assert_same_rect(expected.box, actual.box);
}

static void assert_same_rules(ir_rules_t expected, const ir_rules_t *actual)
{
	assert(actual != NULL);
	assert(expected.instruction_limit == actual->instruction_limit);
	assert(expected.code_editable == actual->code_editable);
	assert(expected.code_editable_exception == actual->code_editable_exception);
	assert(expected.buffer_selectable == actual->buffer_selectable);
	assert(expected.register_selectable == actual->register_selectable);
	assert(expected.arrange_enabled == actual->arrange_enabled);
	assert(expected.delete_enabled == actual->delete_enabled);
}

static void assert_same_context(cs_context_t expected, cs_context_t actual)
{
#define ASSERT_CONTEXT_FIELD(field) assert(expected.field == actual.field)
	ASSERT_CONTEXT_FIELD(code_size);
	ASSERT_CONTEXT_FIELD(instruction_limit);
	ASSERT_CONTEXT_FIELD(operation_flag);
	ASSERT_CONTEXT_FIELD(holding_instruction);
	ASSERT_CONTEXT_FIELD(held_instruction_id);
	ASSERT_CONTEXT_FIELD(code_sorted);
	ASSERT_CONTEXT_FIELD(operand_pending);
	ASSERT_CONTEXT_FIELD(operand_1_pending);
	ASSERT_CONTEXT_FIELD(operand_2_pending);
	ASSERT_CONTEXT_FIELD(playing);
	ASSERT_CONTEXT_FIELD(won);
	ASSERT_CONTEXT_FIELD(first_operand_1_id);
	ASSERT_CONTEXT_FIELD(first_operand_2_id);
	ASSERT_CONTEXT_FIELD(last_operand_1_id);
	ASSERT_CONTEXT_FIELD(last_operand_2_id);
	ASSERT_CONTEXT_FIELD(last_line_state);
#undef ASSERT_CONTEXT_FIELD
}

static void assert_same_button(btn_t expected, const btn_t *actual)
{
	assert(actual != NULL && actual->t == expected.t);
	assert_same_rect(expected.r, actual->r);
	assert(expected.animated == actual->animated);
	assert(expected.anim_dir == actual->anim_dir);
	assert(expected.anim_state == actual->anim_state);
	assert(expected.rect == actual->rect);
	assert(expected.enabled == actual->enabled);
	assert(expected.hovered == actual->hovered);
}

static int count_rendered_color(SDL_Color color)
{
	size_t bytes = (size_t)g_screen->pitch * (size_t)g_screen->h;
	Uint32 *pixels = malloc(bytes);
	assert(pixels != NULL);
	assert(SDL_RenderReadPixels(g_renderer, NULL, g_screen->format->format,
	                            pixels, g_screen->pitch) == 0);
	int count = 0;
	for (int y = 0; y < g_screen->h; y++) {
		for (int x = 0; x < g_screen->w; x++) {
			Uint8 red, green, blue, alpha;
			SDL_GetRGBA(pixels[(size_t)y *
			                   ((size_t)g_screen->pitch / sizeof(*pixels)) +
			                   (size_t)x],
			            g_screen->format, &red, &green, &blue, &alpha);
			if (red == color.r && green == color.g && blue == color.b &&
			    alpha == color.a) {
				count++;
			}
		}
	}
	free(pixels);
	return count;
}

static bool tutorial_highlight_progress(int arrow, float *progress)
{
	float limit = cw_get_challenge_highlight_limit();
	assert(limit > 0.0f);
	if (arrow == AR_IB) {
		return bf_get_input_buffer_highlight_progress(progress, limit);
	}
	return cw_get_code_box_highlight_progress(progress, limit);
}

static void assert_runtime_tutorial_localization_preserves_state(
	const char *name, int arrow, const ce_session_t *session,
	SDL_Color arrow_color)
{
	cs_context_t context = cs_capture_context();
	const tutorial_step_t *step = tr_update(&context);
	if (step == NULL || strcmp(step->name, name) != 0) {
		fprintf(stderr, "Expected tutorial step '%s', got '%s'\n", name,
		        step != NULL ? step->name : "<none>");
	}
	assert(step != NULL && strcmp(step->name, name) == 0);
	assert(step->arrow_count == 1 && step->arrow_ids[0] == arrow);
	const ir_rules_t *effective = ir_get_current_rules();
	if (arrow == AR_OP2) {
		assert(!effective->code_editable &&
		       effective->code_editable_exception == IR_OPERAND_2_LAST);
		assert(!effective->delete_enabled);
	} else if (arrow == AR_IB) {
		assert(!effective->code_editable &&
		       effective->code_editable_exception == IR_OPERAND_2_LAST);
		assert(effective->buffer_selectable && !effective->register_selectable);
	} else if (arrow == AR_DEL) {
		assert(!effective->arrange_enabled && effective->delete_enabled);
	} else {
		assert(arrow == AR_CODE);
		assert(effective->code_editable && !effective->arrange_enabled &&
		       effective->delete_enabled);
	}
	tutorial_step_t behavior = *step;
	unsigned int parse_count = tr_get_parse_count_for_testing();
	const code_program_t *program = cw_get_code_program();
	int count = cp_count(program);
	assert(count > 0 && count <= 3);
	code_line_t *lines[3] = {0};
	code_line_t line_state[3];
	instruction_t instructions[3];
	operand_t first_operands[3];
	operand_t second_operands[3];
	btn_t instruction_buttons[3];
	btn_t first_buttons[3];
	btn_t second_buttons[3];
	for (int index = 0; index < count; index++) {
		lines[index] = cp_get(program, index);
		assert(lines[index] != NULL && lines[index]->ins != NULL &&
		       lines[index]->op1 != NULL && lines[index]->op2 != NULL);
		line_state[index] = *lines[index];
		instructions[index] = *lines[index]->ins;
		first_operands[index] = *lines[index]->op1;
		second_operands[index] = *lines[index]->op2;
		instruction_buttons[index] = *lines[index]->ins->b;
		first_buttons[index] = *lines[index]->op1->b;
		second_buttons[index] = *lines[index]->op2->b;
	}
	ce_session_t session_before = *session;
	code_line_t *held = get_hold_line();
	code_line_t *pending = cw_get_code_line_pending_operand();
	ir_rules_t rules = *ir_get_current_rules();
	vb_value_box_t reg = rg_get_register_value_box_by_id(RAX);
	vb_value_box_t flag = rg_get_flag_value_box_by_id(ZF);
	List *input = get_input_list();
	List *output = bf_get_output_list();
	assert(input != NULL && output != NULL);
	int input_count = List_count(input);
	int output_count = List_count(output);
	int expected_output_count = wc_get_expected_output_size();
	bool expected_prefix_matches = wc_matches_expected_prefix();
	vb_value_box_t *input_value = List_first(input);
	vb_value_box_t *output_value = List_first(output);
	assert(input_value != NULL && output_value != NULL);
	vb_value_box_t input_before = *input_value;
	vb_value_box_t output_before = *output_value;
	float progress;
	assert(tutorial_highlight_progress(arrow, &progress));
	float phase = ha_get_progress();
	int arrow_pixels = -1;
	const l10n_language_t languages[] = {
		L10N_SPANISH, L10N_SPANISH, L10N_ENGLISH, L10N_SPANISH
	};
	for (size_t index = 0; index < sizeof(languages) / sizeof(languages[0]);
	     index++) {
		l10n_language_t previous_language = l10n_current_language();
		uint64_t previous_revision = l10n_revision();
		assert(l10n_set_language(languages[index]) == L10N_OK);
		assert((l10n_revision() == previous_revision) ==
		       (previous_language == languages[index]));
		render_current_tutorial_on_black();
		assert_selected_tutorial_text(step, languages[index]);
		int current_arrow_pixels = count_rendered_color(arrow_color);
		assert(current_arrow_pixels > 0);
		if (arrow_pixels < 0) arrow_pixels = current_arrow_pixels;
		assert(current_arrow_pixels == arrow_pixels);
		assert(tr_get_named_step(name) == step);
		assert(tr_get_matching_step(&context) == step);
		assert(tr_get_parse_count_for_testing() == parse_count);
		assert(!tr_is_active("fixture_welcome"));
		assert_same_tutorial_behavior(&behavior, step);
		assert(cw_get_code_program() == program && cp_count(program) == count);
		for (int line_index = 0; line_index < count; line_index++) {
			code_line_t *line = cp_get(program, line_index);
			assert(line == lines[line_index]);
			assert(line->ins == line_state[line_index].ins);
			assert(line->op1 == line_state[line_index].op1);
			assert(line->op2 == line_state[line_index].op2);
			assert(line->state == line_state[line_index].state);
			assert(line->label_identity == line_state[line_index].label_identity);
			assert(line->ins->id == instructions[line_index].id);
			assert(line->op1->id == first_operands[line_index].id);
			assert(line->op2->id == second_operands[line_index].id);
			assert(line->op1->jptr == first_operands[line_index].jptr);
			assert(line->op2->jptr == second_operands[line_index].jptr);
			assert(line->op1->target_label_identity ==
			       first_operands[line_index].target_label_identity);
			assert(line->op2->target_label_identity ==
			       second_operands[line_index].target_label_identity);
			assert_same_button(instruction_buttons[line_index], line->ins->b);
			assert_same_button(first_buttons[line_index], line->op1->b);
			assert_same_button(second_buttons[line_index], line->op2->b);
		}
		assert(session->state == session_before.state &&
		       session->line == session_before.line);
		assert(get_hold_line() == held);
		assert(cw_get_code_line_pending_operand() == pending);
		assert_same_rules(rules, ir_get_current_rules());
		assert_same_context(context, cs_capture_context());
		assert_same_value_box(reg, rg_get_register_value_box_by_id(RAX));
		assert_same_value_box(flag, rg_get_flag_value_box_by_id(ZF));
		assert(get_input_list() == input && bf_get_output_list() == output);
		assert(List_count(input) == input_count && List_count(output) == output_count);
		assert(wc_get_expected_output_size() == expected_output_count);
		assert(wc_matches_expected_prefix() == expected_prefix_matches);
		assert(List_first(input) == input_value && List_first(output) == output_value);
		assert_same_value_box(input_before, *input_value);
		assert_same_value_box(output_before, *output_value);
		float current_progress;
		assert(tutorial_highlight_progress(arrow, &current_progress));
		assert(current_progress == progress && ha_get_progress() == phase);
	}
}

static void test_operation_error_dismissal_eligibility(void)
{
	static const char fixture[] =
	    "[tutorial]\nformat = 1\n"
	    "[future]\ndismiss = operation_error\nwhen.code_size = 2\n"
	    "text_begin\nFuture guidance\ntext_end\n"
	    "[running]\ndismiss = operation_error\nwhen.code_size = 1\n"
	    "when.last_line_state = COMPLETE\nwhen.play_state = 0\n"
	    "when.won = 0\nwhen.operation_error = 0\n"
	    "text_begin\nExecution guidance\ntext_end\n"
	    "[other_error]\ndismiss = operation_error\nwhen.code_size = 1\n"
	    "when.operation_flag = 3\n"
	    "text_begin\nError guidance\ntext_end\n"
	    "[playing_only]\ndismiss = operation_error\nwhen.code_size = 1\n"
	    "when.play_state = 1\n"
	    "text_begin\nPlaying guidance\ntext_end\n"
	    "[won_only]\ndismiss = operation_error\nwhen.code_size = 1\n"
	    "when.won = 1\ntext_begin\nCompletion guidance\ntext_end\n";
	assert(load_tutorial_fixture_text(fixture, "error-dismissal-eligibility"));
	tr_set_tutorials_enabled(true);
	cs_context_t context = {
	    .code_size = 0, .operation_flag = OUTPUT_BUFFER_INCOMPLETE,
	    .last_line_state = -1, .held_instruction_id = -1
	};
	tr_update(&context);
	assert(tr_is_active("future") && tr_is_active("running"));

	context.code_size = 1;
	context.last_line_state = EXECUTED;
	context.operation_flag = REG_VALUE_INVALID;
	tr_update(&context);
	assert(!tr_is_active("running"));
	assert(tr_is_active("future"));
	assert(tr_is_active("other_error"));
	assert(tr_is_active("playing_only"));
	assert(tr_is_active("won_only"));

	context.playing = true;
	context.operation_flag = FLAG_VALUE_INVALID;
	tr_update(&context);
	assert(!tr_is_active("other_error"));
	assert(!tr_is_active("playing_only"));
	assert(tr_is_active("future") && tr_is_active("won_only"));
	tr_clear();
}

static void test_fixture_guidance_state_transitions(void)
{
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/selection.cfg"));
	tr_deactivate("fixture_welcome");
	cs_context_t review_context = {.code_size = 0, .held_instruction_id = -1};
	const tutorial_step_t *review = tr_get_named_step("fixture_review");
	assert(review != NULL && tr_update(&review_context) == review);
	assert(!ir_get_current_rules()->code_editable);
	assert(review->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert((review->highlight_targets & TUTORIAL_HIGHLIGHT_CHALLENGE) != 0);

	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/guidance.cfg"));
	const tutorial_step_t *objective = tr_get_named_step("fixture_objective");
	assert(objective != NULL);
	assert(strcmp(objective->localized_text[L10N_SPANISH],
	              "@syntax [ib] -> rax -> [ob]") == 0);
	cs_context_t objective_context = {
		.code_size = 0, .held_instruction_id = -1
	};
	assert(tr_update(&objective_context) == objective);
	assert(!ir_get_current_rules()->code_editable);
	assert(objective->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);

	const tutorial_step_t *missing = tr_get_named_step("fixture_error");
	assert(missing != NULL);
	l10n_result_t back = l10n_lookup_key_for_language(
	    L10N_SPANISH, L10N_KEY_NAVIGATION_BACK);
	assert(back.status == L10N_OK);
	assert_nonempty_valid_utf8(back.text);
	cs_context_t error_context = {
		.code_size = 1, .operation_flag = OUTPUT_BUFFER_INCOMPLETE,
		.held_instruction_id = -1
	};
	assert(tr_update(&error_context) == missing);
	const ir_rules_t *rules = ir_get_current_rules();
	assert(!rules->code_editable &&
	       rules->code_editable_exception == IR_NO_EXCEPTION);
	assert(!rules->arrange_enabled);
	assert(missing->arrow_count == 1 && missing->arrow_ids[0] == AR_ERROR);
	assert((missing->highlight_targets & TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER) != 0);
	assert((missing->highlight_targets & TUTORIAL_HIGHLIGHT_REGISTERS) != 0);

	const tutorial_step_t *completion = tr_get_named_step("fixture_complete");
	assert(completion != NULL);
	cs_context_t completion_context = {
		.code_size = 2, .operation_flag = MC_WIN, .won = true,
		.held_instruction_id = -1
	};
	assert(tr_update(&completion_context) == completion);
	rules = ir_get_current_rules();
	assert(!rules->code_editable &&
	       rules->code_editable_exception == IR_NO_EXCEPTION);
	assert(!rules->arrange_enabled && !rules->delete_enabled);

	const tutorial_step_t *reuse = tr_get_named_step("fixture_reuse");
	assert(reuse != NULL);
	cs_context_t reuse_context = {
		.code_size = 2, .held_instruction_id = -1
	};
	assert(tr_update(&reuse_context) == reuse);
	rules = ir_get_current_rules();
	assert(!rules->code_editable && !rules->arrange_enabled &&
	       !rules->delete_enabled);
	assert(reuse->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert(reuse->arrow_count == 0);
	assert((reuse->highlight_targets & TUTORIAL_HIGHLIGHT_REGISTERS) != 0);
	assert((reuse->highlight_targets & TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER) != 0);
}

static void test_runtime_tutorial_state_preservation(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	ha_reset();
	ir_rules_t original_rules = *ir_get_base_rules();
	ir_rules_t base_rules = {
		.instruction_limit = 2, .code_editable = true,
		.code_editable_exception = IR_NO_EXCEPTION,
		.buffer_selectable = true, .register_selectable = true,
		.arrange_enabled = true, .delete_enabled = true
	};
	ir_set_base_rules(&base_rules);
	cw_create_code_list();
	cw_init_code_window_texture();
	code_program_t *program = cw_get_program_for_testing();
	assert(program != NULL);
	SDL_Rect stage = cw_get_stage_code_box();
	cw_set_code_box(stage);
	cw_set_scroll_box(stage);
	cw_set_challenge_text("Inspect the sequence");
	assert(cw_get_challenge_highlight_limit() > 0.0f);
	code_line_t *first = test_tutorial_code_line(OB, RAX, 0);
	code_line_t *last = test_tutorial_code_line(RAX, RAX, 1);
	assert(cp_insert(program, 0, first) == CP_OK);
	assert(cp_insert(program, 1, last) == CP_OK);

	bf_set_input_box((SDL_Rect){.x = 300, .y = 250, .w = 500, .h = 100});
	bf_set_output_box((SDL_Rect){.x = 300, .y = 450, .w = 500, .h = 100});
	bf_create_input_list();
	bf_create_output_list();
	vb_value_box_t *input = calloc(1, sizeof(*input));
	vb_value_box_t *output = calloc(1, sizeof(*output));
	assert(input != NULL && output != NULL);
	input->value = 37;
	output->value = 13;
	List_push(get_input_list(), input);
	List_push(bf_get_output_list(), output);
	assert(wc_create_expected_output());
	rg_set_register_box((SDL_Rect){.x = 30, .y = 30, .w = 300, .h = 400});
	create_register_list();
	rg_add_register_to_list(RAX);
	reg_t *register_entry = List_first(rg_get_register_list());
	assert(register_entry != NULL);
	register_entry->value.visible_box = true;
	rg_set_register_value_box(RAX, (vb_value_box_t){.value = 41, .type = 1});
	rg_init_flag_and_vboxes();
	mc_set_operation_flag(NO_OPERATION);
	mc_start_execution(false);
	lv_set_hold_line(NULL);

	texture_t *level_arrow = dw_create_text_tex(">", C_MAGENTA);
	texture_t *input_arrow = dw_create_text_tex(">", C_WHITE);
	assert(level_arrow != NULL && input_arrow != NULL);
	texture_t *old_level_arrow = g_lv_arrow;
	texture_t *old_input_arrow = g_ib_arrow;
	g_lv_arrow = level_arrow;
	g_ib_arrow = input_arrow;
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/edit.cfg"));
	tr_deactivate("fixture_welcome");
	tr_deactivate("fixture_review");
	ha_begin_frame();
	ha_begin_frame();
	ce_session_t session = {0};
	assert_runtime_tutorial_localization_preserves_state(
	    "fixture_select_source", AR_OP2, &session, C_MAGENTA);

	assert(ce_select_operand(program, &session, last, CE_OPERAND_SLOT_2) == CE_OK);
	assert(cw_get_code_line_pending_operand() == last);
	assert_runtime_tutorial_localization_preserves_state(
	    "fixture_pending_source", AR_IB, &session, C_RED);
	assert(ce_cancel(&session) == CE_OK);

	code_line_t *held = test_tutorial_code_line(RAX, RAX, 2);
	assert(cp_insert(program, 2, held) == CP_OK);
	lv_set_hold_line(held);
	assert_runtime_tutorial_localization_preserves_state(
	    "fixture_remove_held", AR_DEL, &session, C_MAGENTA);
	lv_set_hold_line(NULL);
	test_fixture_guidance_state_transitions();

	cp_clear(program);
	first = test_tutorial_code_line(RAX, IB, 0);
	last = test_tutorial_code_line(OB, RAX, 1);
	assert(cp_insert(program, 0, first) == CP_OK);
	assert(cp_insert(program, 1, last) == CP_OK);
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/copy.cfg"));
	tr_deactivate("fixture_welcome");
	tr_deactivate("fixture_review");
	ha_begin_frame();
	ha_begin_frame();
	assert_runtime_tutorial_localization_preserves_state(
	    "fixture_copy", AR_CODE, &session, C_MAGENTA);

	vb_value_box_t *second_input = calloc(1, sizeof(*second_input));
	vb_value_box_t *third_input = calloc(1, sizeof(*third_input));
	assert(second_input != NULL && third_input != NULL);
	second_input->value = 19;
	third_input->value = 23;
	List_push(get_input_list(), second_input);
	List_push(get_input_list(), third_input);
	cp_clear(program);
	assert(cp_count(program) == 0);
	assert(load_tutorial_fixture_file("tests/fixtures/tutorial_engine/overview.cfg"));
	tr_deactivate("fixture_welcome");
	cs_context_t level_03_context = cs_capture_context();
	assert(level_03_context.code_size == 0);
	const tutorial_step_t *overview = tr_update(&level_03_context);
	assert(overview != NULL &&
	       strcmp(overview->name, "fixture_overview") == 0);
	assert(!ir_is_code_editable());
	assert(overview->highlight_targets ==
	       (TUTORIAL_HIGHLIGHT_CHALLENGE |
	        TUTORIAL_HIGHLIGHT_INPUT_BUFFER |
	        TUTORIAL_HIGHLIGHT_REGISTERS |
	        TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER));
	assert(overview->highlight_instruction_mask == (1 << MOV));
	bool overview_active = overview->active;
	bool welcome_active = tr_is_active("fixture_welcome");
	assert(overview_active && !welcome_active);
	float tutorial_highlight_progress = 0.0f;
	assert(cw_get_challenge_highlight_progress(
		&tutorial_highlight_progress, cw_get_challenge_highlight_limit()));
	assert(!ir_is_code_editable());
	tr_set_tutorials_enabled(false);
	assert(!tr_are_tutorials_enabled());
	assert(tr_update(&level_03_context) == NULL);
	assert(ir_is_code_editable());
	assert(tr_is_active("fixture_overview") == overview_active);
	assert(!cw_get_challenge_highlight_progress(
		&tutorial_highlight_progress, cw_get_challenge_highlight_limit()));
	assert(!bf_get_input_buffer_highlight_progress(
		&tutorial_highlight_progress, cw_get_challenge_highlight_limit()));
	assert(!rg_get_register_highlight_progress(
		&tutorial_highlight_progress, cw_get_challenge_highlight_limit()));
	assert(!iw_get_highlight_instruction_progress(
		&tutorial_highlight_progress));
	tx_text_box_options_t disabled_options =
		tr_get_text_box_options_for_testing(overview);
	SDL_Rect disabled_box;
	assert(tx_get_text_box_rects(&disabled_options, &disabled_box,
	                             NULL, NULL));
	render_current_tutorial_on_black();
	unsigned char *disabled_pixels = capture_tutorial_area(disabled_box);
	for (size_t pixel = 0;
	     pixel < (size_t)disabled_box.w * (size_t)disabled_box.h; pixel++) {
		assert(disabled_pixels[pixel * 4] == 0);
		assert(disabled_pixels[pixel * 4 + 1] == 0);
		assert(disabled_pixels[pixel * 4 + 2] == 0);
	}
	free(disabled_pixels);
	tr_set_tutorials_enabled(true);
	assert(tr_are_tutorials_enabled());
	assert(tr_update(&level_03_context) == overview);
	assert(!ir_is_code_editable());
	assert(tr_is_active("fixture_overview") == overview_active);

	const code_program_t *level_03_program = cw_get_code_program();
	List *level_03_input = get_input_list();
	List *level_03_output = bf_get_output_list();
	assert(level_03_program == program);
	assert(level_03_input != NULL && List_count(level_03_input) == 3);
	assert(level_03_output != NULL && List_count(level_03_output) == 1);
	vb_value_box_t input_snapshot[3];
	ListNode *input_node = level_03_input->first;
	for (int index = 0; index < 3; index++) {
		assert(input_node != NULL && input_node->value != NULL);
		input_snapshot[index] = *(vb_value_box_t *)input_node->value;
		input_node = input_node->next;
	}
	vb_value_box_t output_snapshot =
	    *(vb_value_box_t *)List_first(level_03_output);
	vb_value_box_t register_snapshot =
	    rg_get_register_value_box_by_id(RAX);
	int expected_output_count = wc_get_expected_output_size();
	bool expected_prefix_matches = wc_matches_expected_prefix();
	ir_rules_t level_03_rules = *ir_get_current_rules();
	unsigned int level_03_parse_count = tr_get_parse_count_for_testing();
	float highlight_limit = cw_get_challenge_highlight_limit();
	float challenge_progress = 0.0f;
	float input_progress = 0.0f;
	float output_progress = 0.0f;
	float register_progress = 0.0f;
	float instruction_progress = 0.0f;
	assert(cw_get_challenge_highlight_progress(
	    &challenge_progress, highlight_limit));
	assert(bf_get_input_buffer_highlight_progress(
	    &input_progress, highlight_limit));
	assert(bf_get_output_buffer_highlight_progress(
	    &output_progress, highlight_limit));
	assert(rg_get_register_highlight_progress(
	    &register_progress, highlight_limit));
	assert(iw_get_highlight_instruction_progress(&instruction_progress));
	float highlight_phase = ha_get_progress();
	const l10n_language_t level_03_languages[] = {
		L10N_ENGLISH, L10N_SPANISH, L10N_SPANISH, L10N_ENGLISH
	};
	for (size_t index = 0;
	     index < sizeof(level_03_languages) / sizeof(level_03_languages[0]);
	     index++) {
		l10n_language_t previous_language = l10n_current_language();
		uint64_t previous_revision = l10n_revision();
		assert(l10n_set_language(level_03_languages[index]) == L10N_OK);
		assert((l10n_revision() == previous_revision) ==
		       (previous_language == level_03_languages[index]));
		render_current_tutorial_on_black();
		assert_selected_tutorial_text(overview, level_03_languages[index]);
		assert(tr_get_named_step("fixture_overview") == overview);
		assert(overview->active == overview_active);
		assert(tr_is_active("fixture_welcome") == welcome_active);
		assert(tr_get_matching_step(&level_03_context) == overview);
		assert(tr_get_parse_count_for_testing() == level_03_parse_count);
		assert(cw_get_code_program() == level_03_program);
		assert(cp_count(level_03_program) == 0);
		assert(get_input_list() == level_03_input);
		assert(bf_get_output_list() == level_03_output);
		assert(List_count(level_03_input) == 3);
		assert(List_count(level_03_output) == 1);
		input_node = level_03_input->first;
		for (int value_index = 0; value_index < 3; value_index++) {
			assert(input_node != NULL && input_node->value != NULL);
			assert_same_value_box(
			    input_snapshot[value_index],
			    *(vb_value_box_t *)input_node->value);
			input_node = input_node->next;
		}
		assert_same_value_box(output_snapshot,
		                      *(vb_value_box_t *)List_first(level_03_output));
		assert_same_value_box(
		    register_snapshot, rg_get_register_value_box_by_id(RAX));
		assert(wc_get_expected_output_size() == expected_output_count);
		assert(wc_matches_expected_prefix() == expected_prefix_matches);
		assert_same_rules(level_03_rules, ir_get_current_rules());
		assert_same_context(level_03_context, cs_capture_context());
		float current_progress = 0.0f;
		assert(cw_get_challenge_highlight_progress(
		    &current_progress, highlight_limit));
		assert(current_progress == challenge_progress);
		assert(bf_get_input_buffer_highlight_progress(
		    &current_progress, highlight_limit));
		assert(current_progress == input_progress);
		assert(bf_get_output_buffer_highlight_progress(
		    &current_progress, highlight_limit));
		assert(current_progress == output_progress);
		assert(rg_get_register_highlight_progress(
		    &current_progress, highlight_limit));
		assert(current_progress == register_progress);
		assert(iw_get_highlight_instruction_progress(&current_progress));
		assert(current_progress == instruction_progress);
		assert(ha_get_progress() == highlight_phase);
	}

	tr_update(NULL);
	tr_clear();
	g_lv_arrow = old_level_arrow;
	g_ib_arrow = old_input_arrow;
	dw_free_texture(level_arrow);
	dw_free_texture(input_arrow);
	rg_destroy_value_boxes();
	rg_destroy_register_list();
	wc_destroy_expected_output();
	bf_destroy_buffer_lists();
	cw_destroy_code_window_assets();
	cw_destroy_renderer_assets();
	ir_set_base_rules(&original_rules);
	tx_destroy_global_msgs();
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

	test_execution_control_highlights();
	test_inline_styles();
	test_token_boundaries();
	test_generic_mixed_color_messages();
	test_highlighting_policy_and_defaults();
	test_challenge_and_hover_policies();
	test_pulsed_challenge_geometry();
	test_blank_wrap_and_overflow();
	test_localized_shared_headers();
	test_operand_feedback_styled_layout();
	test_adjacent_tutorial_text_parser();
	test_tutorial_review_controller();
	test_bilingual_tutorial_fixture_step();
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	test_tutorial_production_layout();
	test_tutorial_validator_boundaries();
	l10n_shutdown();
	test_spanish_tutorial_fixture_styles();
	test_level_challenge_localization();
	test_tutorial_without_localization_then_init();
	test_all_tutorial_language_selection();
	test_optional_tutorial_step_enablement();
	test_transactional_tutorial_refresh();
	test_transactional_tutorial_overflow_refresh();
	test_transactional_tutorial_header_refresh();
	test_missing_tutorial_hint_translation();
	test_legacy_tutorial_fixture_stays_english();
	test_operation_error_dismissal_eligibility();
	test_runtime_tutorial_state_preservation();

	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("tutorial text tests passed");
	return 0;
}
