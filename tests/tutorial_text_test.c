#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
#include "localization_l10n.h"
#include "level_text_lt.h"
#include "utf8_u8.h"
#include "test_production_font.h"

#define g_challenge_text cw_get_challenge_text_for_testing()
static SDL_Color fragment_color(const tx_text_fragment_t *fragment);
static bool fail_challenge_creation;
static int challenge_factory_calls;
static int challenge_factory_option_errors;
static char challenge_factory_text[128];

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
		assert(strcmp(hint.text, locale == 0 ? "CLICK ANYWHERE" :
		              "HAZ CLIC EN CUALQUIER LUGAR") == 0);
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
			assert(strstr(reconstructed, locale == 0 ? "cannot provide a source value" :
			               "solo escritura") != NULL);
			assert(strstr(reconstructed, locale == 0 ?
			               "To write rax to [ob]:" :
			               "Para escribir rax en [ob]:") != NULL);
			assert(strstr(reconstructed, "MOV [ob], rax") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION:
			expected_warning = locale == 0 ? "INVALID DESTINATION OPERAND" :
				"OPERANDO DE DESTINO INVÁLIDO";
			assert(strstr(reconstructed, locale == 0 ? "cannot receive a destination value" :
			               "solo lectura") != NULL);
			assert(strstr(reconstructed, locale == 0 ?
			               "Read [ib] into a Register:" :
			               "Carga [ib] en un Registro:") != NULL);
			assert(strstr(reconstructed, "MOV rax, [ib]") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER:
			expected_warning = locale == 0 ? "COMBINATION NOT ALLOWED" :
				"COMBINACIÓN NO PERMITIDA";
			assert(strstr(reconstructed, locale == 0 ? "cannot copy directly between buffers" :
			               "no puede copiar directamente entre buffers") != NULL);
			assert(strstr(reconstructed, locale == 0 ?
			               "Move through a Register:" :
			               "Mueve el valor mediante un Registro:") != NULL);
			assert(strstr(reconstructed, "MOV rax, [ib]") != NULL);
			assert(strstr(reconstructed, "MOV [ob], rax") != NULL);
			break;
		case CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC:
			expected_warning = locale == 0 ?
				"OPERAND COMBINATION NOT ALLOWED" :
				"COMBINACIÓN DE OPERANDOS NO PERMITIDA";
			assert(strstr(reconstructed, locale == 0 ?
			               "selected position" : "posición seleccionada") != NULL);
			assert(strstr(reconstructed, locale == 0 ?
			               "Select a compatible operand." :
			               "Selecciona un operando compatible.") != NULL);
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
	assert(strstr(english_text, "A + 10, B + 9, C + 8, D + 7") != NULL);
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
	assert(strstr(spanish_text, "A + 10, B + 9, C + 8, D + 7") != NULL);
	assert(strstr(spanish_text, "Input Buffer [ib]") != NULL);
	assert(cw_get_code_program() == program);

	const l10n_language_t languages[] = {L10N_ENGLISH, L10N_SPANISH};
	int maximum_rows[2] = {0};
	int text_height = ty_message_height();
	for (size_t language = 0;
	     language < sizeof(languages) / sizeof(languages[0]); language++) {
		assert(l10n_set_language(languages[language]) == L10N_OK);
		for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT;
		     level_id++) {
			lt_level_text_t expected = {0};
			assert(lt_get(level_id, languages[language], &expected));
			assert(cw_set_challenge_level(level_id));
			char reconstructed[512];
			assert(reconstruct_styled_rows(g_challenge_text, reconstructed,
			                               sizeof(reconstructed)));
			assert(strcmp(reconstructed, expected.challenge) == 0);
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

static void test_adjacent_tutorial_text_parser(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	static const char prefix[] =
	    "[tutorial]\nformat = 1\n[fixture]\n"
	    "box = center\nheader = instruction\ndismiss = none\n"
	    "when.code_size = 2\neffects.delete_enabled = 0\n"
	    "arrow = operand_two\nhighlight = code_box\n"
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
		"text.en_begin\nEnglish\ntext.en_end\ntext.es_begin\nSpanish\ntext.es_end\n"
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
	tr_clear();
	l10n_shutdown();
}

static void test_bilingual_production_tutorial_step(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	assert(tr_load_level(1));
	const tutorial_step_t *step = tr_get_named_step("select_source_operand");
	assert(step != NULL && step->active);
	assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(step->localized_text[L10N_ENGLISH],
	              "@syntax MOV rax, rax\n\n"
	              "The source and destination reference the same register\n\n"
	              "@directive Replace the source operand") == 0);
	assert(strcmp(step->localized_text[L10N_SPANISH],
	              "@syntax MOV rax, rax\n\n"
	              "Los operandos de origen y de destino hacen referencia al mismo registro\n\n"
	              "@directive Reemplaza el operando de origen") == 0);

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
	assert(strstr(rendered, "The source and destination reference the same register") != NULL);
	tx_styled_text_t *english_presentation = step->text_message;
	tr_render_step("select_source_operand");
	assert(step->text_message == english_presentation);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	const tutorial_step_t *translated_step = tr_get_named_step("review_challenge");
	assert(translated_step != NULL &&
	       translated_step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	tr_render_step("review_challenge");
	char translated_rendered[512];
	assert(reconstruct_styled_rows(translated_step->text_message,
	                               translated_rendered,
	                               sizeof(translated_rendered)));
	assert(strstr(translated_rendered,
	              "La secuencia de instrucciones supera el límite de ejecución") != NULL);

	tr_render_step("select_source_operand");
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strstr(rendered,
	              "Los operandos de origen y de destino hacen referencia al mismo registro") != NULL);
	assert(step->text_revision == l10n_revision());

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	tr_render_step("select_source_operand");
	assert(reconstruct_styled_rows(step->text_message, rendered,
	                               sizeof(rendered)));
	assert(strstr(rendered, "The source and destination reference the same register") != NULL);

	assert(tr_get_named_step("select_source_operand") == step);
	assert(step->active);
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

typedef struct tutorial_baseline_step_t {
	tutorial_step_t behavior;
	char english[TUTORIAL_STEP_TEXT_LENGTH];
} tutorial_baseline_step_t;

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

static int count_text_occurrences(const char *text, const char *token)
{
	int count = 0;
	size_t length = strlen(token);
	while ((text = strstr(text, token)) != NULL) {
		count++;
		text += length;
	}
	return count;
}

static void assert_protected_tutorial_text(const char *english,
                                           const char *spanish)
{
	static const char *const tokens[] = {
		"MOV", "ADD", "JMP", "rax", "rbx", "rcx", "rdx", "rdi", "[ib]", "[ob]",
		"Input Buffer [ib]", "Output Buffer [ob]", "ADDRESS 00",
		"ADDRESS 01", "ADDRESS 02", "ADDRESS 03", "ADDRESS 04",
		"ADDRESS 05", "ADDRESS 06", "ADDRESS 07", "ADDRESS 08",
		"ADDRESS 09", "ADDRESS 0A", "ADDRESS 0B", "ADDRESS 0C", "@syntax ",
		"@directive ", "@warning "
	};
	for (size_t index = 0; index < sizeof(tokens) / sizeof(tokens[0]); index++) {
		assert(count_text_occurrences(english, tokens[index]) ==
		       count_text_occurrences(spanish, tokens[index]));
	}
	const char *english_syntax = english;
	const char *spanish_syntax = spanish;
	for (;;) {
		english_syntax = strstr(english_syntax, "@syntax ");
		spanish_syntax = strstr(spanish_syntax, "@syntax ");
		assert((english_syntax == NULL) == (spanish_syntax == NULL));
		if (english_syntax == NULL) break;
		size_t english_length = strcspn(english_syntax, "\n");
		size_t spanish_length = strcspn(spanish_syntax, "\n");
		assert(english_length == spanish_length);
		assert(strncmp(english_syntax, spanish_syntax, english_length) == 0);
		english_syntax += english_length;
		spanish_syntax += spanish_length;
	}
}

static void test_tutorial_migration_against_baseline(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	int baseline_total = 0;
	int baseline_legacy = 0;
	int baseline_multilingual = 0;
	for (int level_id = 0; level_id <= 15; level_id++) {
		char fixture_path[128];
		snprintf(fixture_path, sizeof(fixture_path),
		         "tests/fixtures/tutorial_migration/%02d.cfg", level_id);
		FILE *fixture = fopen(fixture_path, "rb");
		assert(fixture != NULL);
		assert(tr_load_tutorial_stream_for_testing(fixture, fixture_path));
		assert(fclose(fixture) == 0);
		int count = tr_get_step_count();
		tutorial_baseline_step_t *baseline =
		    calloc((size_t)count, sizeof(*baseline));
		assert(baseline != NULL);
		for (int index = 0; index < count; index++) {
			const tutorial_step_t *step = tr_get_step(index);
			assert(step != NULL);
			baseline[index].behavior = *step;
			const char *english;
			if (step->text_representation == TUTORIAL_TEXT_LEGACY) {
				baseline_legacy++;
				english = step->text;
			} else {
				assert(step->text_representation ==
				       TUTORIAL_TEXT_MULTILINGUAL);
				baseline_multilingual++;
				english = step->localized_text[L10N_ENGLISH];
			}
			assert(english != NULL &&
			       strlen(english) < sizeof(baseline[index].english));
			strcpy(baseline[index].english, english);
		}
		baseline_total += count;
		assert(tr_load_level(level_id));
		assert(tr_get_step_count() == count);
		for (int index = 0; index < count; index++) {
			const tutorial_step_t *step = tr_get_step(index);
			assert(step != NULL);
			assert_same_tutorial_behavior(&baseline[index].behavior, step);
			assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
			assert(step->text[0] == '\0');
			assert(step->localized_text[L10N_ENGLISH] != NULL);
			assert(step->localized_text[L10N_SPANISH] != NULL);
			assert(strcmp(step->localized_text[L10N_ENGLISH],
			              baseline[index].english) == 0);
			assert(step->localized_text[L10N_SPANISH][0] != '\0');
			assert_protected_tutorial_text(
			    step->localized_text[L10N_ENGLISH],
			    step->localized_text[L10N_SPANISH]);
		}
		free(baseline);
	}
	assert(baseline_total == 85);
	assert(baseline_legacy == 84);
	assert(baseline_multilingual == 1);
	printf("Tutorial migration baseline: %d steps, %d newly bilingual, "
	       "%d previously bilingual\n",
	       baseline_total, baseline_legacy, baseline_multilingual);
	tr_clear();
	l10n_shutdown();
}

static void append_test_values(List *list, const int *values, int count)
{
	assert(list != NULL && values != NULL && count >= 0);
	for (int index = 0; index < count; index++) {
		vb_value_box_t *value = calloc(1, sizeof(*value));
		assert(value != NULL);
		value->value = values[index];
		value->type = 1;
		List_push(list, value);
	}
}

static void assert_complete_output(const int *values, int count)
{
	append_test_values(bf_get_output_list(), values, count);
	assert(wc_get_expected_output_size() == count);
	assert(wc_is_satisfied());
}

static void test_level_08_and_10_tutorial_semantics(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(tr_load_level(8));
	static const char *const level_08_steps[] = {
		"welcome", "introduce_jump", "explain_jump_syntax", "select_jump",
		"place_jump", "set_jump_destination"
	};
	assert(tr_get_step_count() == 6);
	for (int index = 0; index < 6; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		assert(step != NULL && strcmp(step->name, level_08_steps[index]) == 0);
		assert(step->priority == (index == 5 ? 10 : 0));
		assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	}
	const tutorial_step_t *welcome = tr_get_step(0);
	assert(strcmp(welcome->localized_text[L10N_ENGLISH], "ADDRESS 08") == 0);
	assert(strcmp(welcome->localized_text[L10N_SPANISH], "ADDRESS 08") == 0);
	assert(welcome->when_code_size == 2 && welcome->effect_code_editable == 0);

	const tutorial_step_t *introduce_jump = tr_get_step(1);
	assert(introduce_jump->when_code_size == 2);
	assert(introduce_jump->effect_code_editable == 0);
	assert((introduce_jump->highlight_targets &
	        (TUTORIAL_HIGHLIGHT_CHALLENGE |
	         TUTORIAL_HIGHLIGHT_CODE_BOX)) ==
	       (TUTORIAL_HIGHLIGHT_CHALLENGE |
	        TUTORIAL_HIGHLIGHT_CODE_BOX));
	assert(introduce_jump->highlight_instruction_mask == (1 << JMP));
	assert(strstr(introduce_jump->localized_text[L10N_SPANISH],
	              "JMP es incondicional") != NULL);
	assert(strstr(introduce_jump->localized_text[L10N_SPANISH],
	              "etiqueta") != NULL);
	assert(strstr(introduce_jump->localized_text[L10N_SPANISH],
	              "la secuencia se repite") != NULL);

	const tutorial_step_t *jump_syntax = tr_get_step(2);
	assert(jump_syntax->when_code_size == 2);
	assert(jump_syntax->effect_code_editable == 0);
	assert(jump_syntax->highlight_instruction_mask == (1 << JMP));
	assert(strstr(jump_syntax->localized_text[L10N_ENGLISH],
	              "@syntax JMP destination") != NULL);
	assert(strstr(jump_syntax->localized_text[L10N_SPANISH],
	              "@syntax JMP destination") != NULL);
	assert(strstr(jump_syntax->localized_text[L10N_SPANISH],
	              "etiqueta de destino") != NULL);

	const tutorial_step_t *select_jump = tr_get_step(3);
	assert(select_jump->when_code_size == 2);
	assert(select_jump->when_holding == 0);
	assert(select_jump->when_held_instruction_not_id == JMP);
	assert(select_jump->arrow_count == 1 &&
	       select_jump->arrow_ids[0] == AR_INS);
	assert(select_jump->highlight_instruction_mask == (1 << JMP));
	assert(select_jump->dismiss == TUTORIAL_DISMISS_NONE);

	const tutorial_step_t *place_jump = tr_get_step(4);
	assert(place_jump->when_code_size_max == 3);
	assert(place_jump->when_holding == 1);
	assert(place_jump->when_held_instruction_id == JMP);
	assert(place_jump->arrow_count == 1 &&
	       place_jump->arrow_ids[0] == AR_DROP);
	assert((place_jump->highlight_targets & TUTORIAL_HIGHLIGHT_CODE_BOX) != 0);
	assert(place_jump->effect_arrange_enabled == 0);
	assert(place_jump->effect_delete_enabled == 0);
	assert(place_jump->dismiss == TUTORIAL_DISMISS_NONE);

	const tutorial_step_t *set_jump_destination = tr_get_step(5);
	assert(set_jump_destination->when_code_size == 4);
	assert(set_jump_destination->when_holding == 1);
	assert(set_jump_destination->when_held_instruction_id == LABEL);
	assert(set_jump_destination->effect_arrange_enabled == 1);
	assert(set_jump_destination->effect_delete_enabled == 0);
	assert(set_jump_destination->priority == 10);
	assert(strstr(set_jump_destination->localized_text[L10N_SPANISH],
	              "etiqueta") != NULL);
	assert(strstr(set_jump_destination->localized_text[L10N_SPANISH],
	              "destino de JMP") != NULL);
	assert(strstr(set_jump_destination->localized_text[L10N_SPANISH],
	              "primera posición") != NULL);

	assert(tr_load_level(9));
	assert(tr_get_step_count() == 1);
	welcome = tr_get_step(0);
	assert(welcome != NULL && strcmp(welcome->name, "welcome") == 0);
	assert(strcmp(welcome->localized_text[L10N_ENGLISH], "ADDRESS 09") == 0);
	assert(strcmp(welcome->localized_text[L10N_SPANISH], "ADDRESS 09") == 0);

	assert(tr_load_level(10));
	assert(tr_get_step_count() == 3);
	static const char *const level_10_steps[] = {
		"welcome", "introduce_immediates", "explain_immediate_addition"
	};
	for (int index = 0; index < 3; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		assert(step != NULL && strcmp(step->name, level_10_steps[index]) == 0);
		assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	}
	const tutorial_step_t *introduce_immediates = tr_get_step(1);
	assert(introduce_immediates->when_code_size == 0);
	assert(introduce_immediates->effect_code_editable == 0);
	assert((introduce_immediates->highlight_targets &
	        TUTORIAL_HIGHLIGHT_IMMEDIATES) != 0);
	assert(strstr(introduce_immediates->localized_text[L10N_SPANISH],
	              "constantes codificadas directamente") != NULL);
	assert(strstr(introduce_immediates->localized_text[L10N_SPANISH],
	              "operandos de origen") != NULL);

	const tutorial_step_t *immediate_addition = tr_get_step(2);
	assert(immediate_addition->when_code_size == 0);
	assert(immediate_addition->effect_code_editable == 0);
	assert((immediate_addition->highlight_targets &
	        TUTORIAL_HIGHLIGHT_IMMEDIATES) != 0);
	assert(immediate_addition->highlight_instruction_mask == (1 << ADD));
	assert(strstr(immediate_addition->localized_text[L10N_ENGLISH],
	              "@syntax ADD rax, 5") != NULL);
	assert(strstr(immediate_addition->localized_text[L10N_SPANISH],
	              "@syntax ADD rax, 5") != NULL);
	assert(strstr(immediate_addition->localized_text[L10N_SPANISH],
	              "valor actual de rax") != NULL);
	assert(strstr(immediate_addition->localized_text[L10N_SPANISH],
	              "resultado en rax") != NULL);

	instruction_t add = {.id = ADD};
	code_line_t pending = {.ins = &add, .state = MISSING_OP1};
	operand_t register_operand = {.id = RAX};
	operand_t immediate_operand = {.id = IMMUP5};
	pending.op2 = &register_operand;
	assert(!cl_is_op_compatible(&immediate_operand, &pending));
	pending.state = MISSING_OP2;
	pending.op1 = &register_operand;
	pending.op2 = NULL;
	assert(cl_is_op_compatible(&immediate_operand, &pending));

	for (int level_id = 11; level_id <= 12; level_id++) {
		assert(tr_load_level(level_id));
		assert(tr_get_step_count() == 1);
		welcome = tr_get_step(0);
		char address[16];
		snprintf(address, sizeof(address), "ADDRESS %02X", level_id);
		assert(welcome != NULL && strcmp(welcome->name, "welcome") == 0);
		assert(strcmp(welcome->localized_text[L10N_ENGLISH], address) == 0);
		assert(strcmp(welcome->localized_text[L10N_SPANISH], address) == 0);
	}

	tr_clear();
	l10n_shutdown();
}

static void test_level_win_condition_semantics(void)
{
	assert(get_input_list() == NULL && bf_get_output_list() == NULL);
	bf_create_input_list();
	bf_create_output_list();
	const int pair_inputs[] = {1, 2, 3, 4, 5, 6};
	append_test_values(get_input_list(), pair_inputs, 6);

	assert(wc_set_condition_from_text("WIN2 2 false 0"));
	assert(wc_get_expected_output_size() == 3);
	const int pair_sums[] = {3, 7, 11};
	assert_complete_output(pair_sums, 3);

	bf_reset_output_list();
	assert(wc_set_condition_from_text("WIN2 2 true 0"));
	assert(wc_get_expected_output_size() == 5);
	const int interleaved_sums[] = {3, 0, 7, 0, 11};
	assert_complete_output(interleaved_sums, 5);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	int offset_inputs[10] = {0};
	append_test_values(get_input_list(), offset_inputs, 10);
	assert(wc_set_condition_from_text("WIN5 10"));
	const int decreasing_offsets[] = {10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
	assert_complete_output(decreasing_offsets, 10);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();

	bf_create_input_list();
	bf_create_output_list();
	const int filtered_inputs[] = {7, 2, 7, 0, 7, 7};
	append_test_values(get_input_list(), filtered_inputs, 6);
	assert(wc_set_condition_from_text("WIN3 1 7 0"));
	const int filtered_output[] = {7, 7};
	assert_complete_output(filtered_output, 2);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int no_matches_before_stop[] = {2, 4, 0, 7};
	append_test_values(get_input_list(), no_matches_before_stop, 4);
	assert(wc_set_condition_from_text("WIN3 1 7 0"));
	assert(wc_get_expected_output_size() == 0);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int counted_inputs[] = {3, 2, 3, 0, 3};
	append_test_values(get_input_list(), counted_inputs, 5);
	assert(wc_set_condition_from_text("WIN4 3 0"));
	const int counted_output[] = {2};
	assert_complete_output(counted_output, 1);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int no_matches_to_count[] = {2, 4, 0, 3};
	append_test_values(get_input_list(), no_matches_to_count, 4);
	assert(wc_set_condition_from_text("WIN4 3 0"));
	const int zero_count[] = {0};
	assert_complete_output(zero_count, 1);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
}

static void test_conditional_control_flow_tutorial_semantics(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	static const char *const level_13_names[] = {
		"welcome", "introduce_compare_and_equal", "explain_compare",
		"explain_zero_flag_set", "explain_zero_flag_clear",
		"explain_jump_equal", "complete_compare_branch_program"
	};
	static const int level_13_targets[] = {
		0, 0, 0, TUTORIAL_HIGHLIGHT_ZERO_FLAG,
		TUTORIAL_HIGHLIGHT_ZERO_FLAG, 0, TUTORIAL_HIGHLIGHT_CHALLENGE
	};
	static const int level_13_instructions[] = {
		0, (1 << CMP) | (1 << JE), 1 << CMP, 1 << CMP, 1 << CMP,
		1 << JE, 0
	};
	assert(tr_load_level(13));
	assert(tr_get_step_count() == 7);
	for (int index = 0; index < 7; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		assert(step != NULL && strcmp(step->name, level_13_names[index]) == 0);
		assert(step->priority == 0);
		assert(step->when_code_size == 0);
		assert(step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
		assert(step->arrow_count == 0);
		assert(step->highlight_targets == level_13_targets[index]);
		assert(step->highlight_instruction_mask ==
		       level_13_instructions[index]);
		assert(step->effect_code_editable == -1);
		assert(step->effect_buffer_selectable == -1);
		assert(step->effect_register_selectable == -1);
		assert(step->effect_arrange_enabled == -1);
		assert(step->effect_delete_enabled == -1);
		assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
		assert(step->localized_text[L10N_ENGLISH] != NULL);
		assert(step->localized_text[L10N_SPANISH] != NULL);
		assert_protected_tutorial_text(
		    step->localized_text[L10N_ENGLISH],
		    step->localized_text[L10N_SPANISH]);
	}
	assert(strcmp(tr_get_step(0)->localized_text[L10N_SPANISH],
	              "ADDRESS 0D") == 0);
	assert(strcmp(tr_get_step(2)->localized_text[L10N_SPANISH],
	              "CMP compara dos operandos\n\n"
	              "Ejemplos:\n\n"
	              "CMP rax, rbx\n\n"
	              "CMP rax, 4") == 0);
	assert(strcmp(tr_get_step(3)->localized_text[L10N_SPANISH],
	              "CMP actualiza la bandera ZF:\n\n"
	              "ZF = 1 cuando ambos operandos son iguales") == 0);
	assert(strcmp(tr_get_step(4)->localized_text[L10N_SPANISH],
	              "CMP actualiza la bandera ZF:\n\n"
	              "ZF = 0 cuando los operandos son distintos") == 0);
	assert(strcmp(tr_get_step(5)->localized_text[L10N_SPANISH],
	              "JE salta si ZF = 1\n\n"
	              "De lo contrario, la ejecución continúa") == 0);
	assert(strstr(tr_get_step(6)->localized_text[L10N_SPANISH],
	              "CMP y JE") != NULL);

	instruction_t cmp = {.id = CMP};
	code_line_t compare = {.ins = &cmp, .state = MISSING_OP1};
	operand_t source_register = {.id = RBX};
	operand_t destination_register = {.id = RAX};
	operand_t immediate = {.id = IMMUP4};
	compare.op2 = &source_register;
	assert(cl_is_op_compatible(&destination_register, &compare));
	compare.state = MISSING_OP2;
	compare.op1 = &destination_register;
	compare.op2 = NULL;
	assert(cl_is_op_compatible(&immediate, &compare));

	static const char *const level_14_names[] = {
		"welcome", "introduce_jump_not_equal", "explain_jump_not_equal",
		"explain_zero_flag_clear", "explain_zero_flag_set",
		"complete_compare_branch_program"
	};
	static const int level_14_targets[] = {
		0, 0, TUTORIAL_HIGHLIGHT_ZERO_FLAG,
		TUTORIAL_HIGHLIGHT_ZERO_FLAG, TUTORIAL_HIGHLIGHT_ZERO_FLAG,
		TUTORIAL_HIGHLIGHT_CHALLENGE
	};
	static const int level_14_instructions[] = {
		0, 1 << JNE, 1 << JNE, 1 << CMP, 1 << CMP, 0
	};
	assert(tr_load_level(14));
	assert(tr_get_step_count() == 6);
	for (int index = 0; index < 6; index++) {
		const tutorial_step_t *step = tr_get_step(index);
		assert(step != NULL && strcmp(step->name, level_14_names[index]) == 0);
		assert(step->priority == 0);
		assert(step->when_code_size == 0);
		assert(step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
		assert(step->arrow_count == 0);
		assert(step->highlight_targets == level_14_targets[index]);
		assert(step->highlight_instruction_mask ==
		       level_14_instructions[index]);
		assert(step->effect_code_editable == -1);
		assert(step->effect_buffer_selectable == -1);
		assert(step->effect_register_selectable == -1);
		assert(step->effect_arrange_enabled == -1);
		assert(step->effect_delete_enabled == -1);
		assert(step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
		assert_protected_tutorial_text(
		    step->localized_text[L10N_ENGLISH],
		    step->localized_text[L10N_SPANISH]);
	}
	assert(strcmp(tr_get_step(0)->localized_text[L10N_SPANISH],
	              "ADDRESS 0E") == 0);
	assert(strcmp(tr_get_step(2)->localized_text[L10N_SPANISH],
	              "JNE salta si ZF = 0\n\n"
	              "De lo contrario, la ejecución continúa") == 0);
	assert(strcmp(tr_get_step(3)->localized_text[L10N_SPANISH],
	              "CMP actualiza la bandera ZF:\n\n"
	              "ZF = 0 cuando los operandos son distintos") == 0);
	assert(strcmp(tr_get_step(4)->localized_text[L10N_SPANISH],
	              "CMP actualiza la bandera ZF:\n\n"
	              "ZF = 1 cuando ambos operandos son iguales") == 0);
	assert(strstr(tr_get_step(5)->localized_text[L10N_SPANISH],
	              "CMP, JE y JNE") != NULL);

	assert(tr_load_level(15));
	assert(tr_get_step_count() == 1);
	const tutorial_step_t *level_15_address = tr_get_step(0);
	assert(level_15_address != NULL &&
	       strcmp(level_15_address->name, "welcome") == 0);
	assert(level_15_address->text_representation ==
	       TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(level_15_address->localized_text[L10N_ENGLISH],
	              "ADDRESS 0F") == 0);
	assert(strcmp(level_15_address->localized_text[L10N_SPANISH],
	              "ADDRESS 0F") == 0);
	assert(level_15_address->priority == 0);
	assert(level_15_address->when_code_size == 0);
	assert(level_15_address->effect_code_editable == -1);

	assert(tr_load_level(16));
	assert(tr_get_step_count() == 1);
	const tutorial_step_t *level_16_address = tr_get_step(0);
	assert(level_16_address != NULL &&
	       strcmp(level_16_address->name, "welcome") == 0);
	assert(level_16_address->text_representation == TUTORIAL_TEXT_LEGACY);
	assert(strcmp(level_16_address->text, "ADDRESS 10") == 0);

	tr_clear();
	l10n_shutdown();
}

static void test_level_04_execution_control_wording(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(tr_load_level(4));
	const tutorial_step_t *step =
	    tr_get_named_step("introduce_execution_controls");
	assert(step != NULL);
	assert(strcmp(step->localized_text[L10N_ENGLISH],
	              "STEP advances one instruction\n\n"
	              "FAST accelerates execution") == 0);
	assert(strcmp(step->localized_text[L10N_SPANISH],
	              "Flecha única: una instrucción por activación\n\n"
	              "Avance rápido: ejecución continua") == 0);
	assert(strstr(step->localized_text[L10N_SPANISH], "STEP") == NULL);
	assert(strstr(step->localized_text[L10N_SPANISH], "FAST") == NULL);
	assert(strstr(step->localized_text[L10N_SPANISH],
	              "una instrucción por activación") != NULL);
	assert(strstr(step->localized_text[L10N_SPANISH],
	              "ejecución continua") != NULL);
	assert(step->priority == 0);
	assert(step->when_code_size == 1);
	assert(step->when_operand_pending == 0);
	assert(step->when_play_state == -1);
	assert(step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert(step->box == TUTORIAL_BOX_CENTER);
	assert(!step->large_box && !step->large_text);
	assert(step->highlight_targets ==
	       (TUTORIAL_HIGHLIGHT_STEP | TUTORIAL_HIGHLIGHT_FAST));
	assert(step->arrow_count == 0);
	assert(step->effect_code_editable == -1);
	assert(strstr(step->localized_text[L10N_SPANISH], "@directive ") == NULL);
	tr_clear();
	l10n_shutdown();
}

static void test_level_03_tutorial_contract(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(tr_load_level(3));
	assert(tr_get_step_count() == 2);

	const tutorial_step_t *welcome = tr_get_step(0);
	assert(welcome != NULL && strcmp(welcome->name, "welcome") == 0);
	assert(welcome->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(welcome->localized_text[L10N_ENGLISH], "ADDRESS 03") == 0);
	assert(strcmp(welcome->localized_text[L10N_SPANISH], "ADDRESS 03") == 0);
	assert(welcome->priority == 0 && welcome->active);
	assert(welcome->box == TUTORIAL_BOX_CENTER_UP);
	assert(welcome->large_box && welcome->large_text);
	assert(welcome->header == TUTORIAL_HEADER_SYSTEM_MESSAGE);
	assert(welcome->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert(welcome->when_code_size == 0);
	assert(welcome->effect_code_editable == 0);
	assert(welcome->arrow_count == 0 && welcome->highlight_targets == 0);
	assert(welcome->highlight_instruction_mask == 0);
	assert(strstr(welcome->localized_text[L10N_ENGLISH], "@") == NULL);
	assert(strstr(welcome->localized_text[L10N_SPANISH], "@") == NULL);

	const tutorial_step_t *overview = tr_get_step(1);
	assert(overview != NULL &&
	       strcmp(overview->name, "complete_execution") == 0);
	assert(overview->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
	assert(strcmp(overview->localized_text[L10N_ENGLISH],
	              "@directive Complete the challenge") == 0);
	assert(strcmp(overview->localized_text[L10N_SPANISH],
	              "@directive Prepárate para completar el desafío") == 0);
	assert(overview->priority == 0 && overview->active);
	assert(overview->box == TUTORIAL_BOX_UPPER);
	assert(!overview->large_box && !overview->large_text);
	assert(overview->header == TUTORIAL_HEADER_INSTRUCTION);
	assert(overview->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert(overview->when_code_size == 0);
	assert(overview->effect_code_editable == 0);
	assert(overview->arrow_count == 0);
	assert(overview->highlight_targets ==
	       (TUTORIAL_HIGHLIGHT_CHALLENGE |
	        TUTORIAL_HIGHLIGHT_INPUT_BUFFER |
	        TUTORIAL_HIGHLIGHT_REGISTERS |
	        TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER));
	assert(overview->highlight_instruction_mask == (1 << MOV));
	assert(strstr(overview->localized_text[L10N_SPANISH], "@syntax ") == NULL);
	assert(strstr(overview->localized_text[L10N_SPANISH], "@warning ") == NULL);

	tr_deactivate("welcome");
	cs_context_t context = {
		.code_size = 0, .held_instruction_id = -1
	};
	assert(tr_update(&context) == overview);
	assert(!ir_is_code_editable());
	assert(overview->active);
	assert(tr_get_matching_step(&context) == overview);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void assert_production_font_glyphs(const char *text)
{
	size_t length = strlen(text);
	assert(u8_is_valid(text, length));
	for (size_t offset = 0; offset < length;) {
		size_t next = 0;
		assert(u8_next_boundary(text, length, offset, &next));
		unsigned char first = (unsigned char)text[offset];
		uint32_t codepoint;
		if (next - offset == 1) {
			codepoint = first;
		} else {
			static const unsigned char masks[] = {0, 0, 0x1f, 0x0f, 0x07};
			assert(next - offset <= 4);
			codepoint = first & masks[next - offset];
			for (size_t byte = offset + 1; byte < next; byte++) {
				codepoint = (codepoint << 6) |
				            ((unsigned char)text[byte] & 0x3f);
			}
		}
		if (codepoint != '\n' && codepoint != '\t') {
			assert(TTF_GlyphIsProvided32(g_font, codepoint) != 0);
		}
		offset = next;
	}
}

static void test_tutorial_production_layout(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	for (l10n_language_t language = L10N_ENGLISH;
	     language <= L10N_SPANISH; language++) {
		l10n_result_t hint = l10n_lookup_key_for_language(
		    language, L10N_KEY_MESSAGE_CLICK_ANYWHERE);
		assert(hint.status == L10N_OK && hint.text != NULL);
		assert_production_font_glyphs(hint.text);
	}
	size_t longest_spanish = 0;
	char longest_name[96] = {0};
	int maximum_rows[2] = {0};
	int level_02_maximum_rows[2] = {0};
	int level_03_maximum_rows[2] = {0};
	size_t conditional_control_longest_spanish = 0;
	char conditional_control_longest_name[96] = {0};
	size_t level_02_longest_spanish = 0;
	char level_02_longest_name[96] = {0};
	size_t level_03_longest_spanish = 0;
	char level_03_longest_name[96] = {0};
	static const char *const box_names[] = {
		"center_up", "upper", "upper_right", "center",
		"center_right", "lower", "code", "instruction"
	};
	for (int level_id = 0; level_id <= 15; level_id++) {
		assert(tr_load_level(level_id));
		for (int index = 0; index < tr_get_step_count(); index++) {
			const tutorial_step_t *step = tr_get_step(index);
			assert(step != NULL &&
			       step->text_representation == TUTORIAL_TEXT_MULTILINGUAL);
			tx_text_box_options_t options =
			    tr_get_text_box_options_for_testing(step);
			SDL_Rect box;
			SDL_Rect content;
			int text_height = 0;
			assert(tx_get_text_box_rects(
			    &options, &box, &content, &text_height));
			texture_t *header = tx_get_header_texture(TX_NONE + step->header);
			if (step->header != TUTORIAL_HEADER_NONE) {
				assert(header != NULL && header->texture != NULL);
				SDL_Rect header_box = dw_get_iface_header_box(box);
				SDL_Rect header_text;
				assert(dw_get_iface_header_text_rect(
				    box, header, &header_text));
				assert(header_text.w > 0 && header_text.h > 0);
				assert(header_box.x >= box.x && header_box.y >= box.y);
				assert(header_box.x + header_box.w <= box.x + box.w);
				assert(header_box.y + header_box.h <= box.y + box.h);
			}
			int rows[2] = {0};
			int visible_row_capacity = content.h / text_height;
			for (l10n_language_t language = L10N_ENGLISH;
			     language <= L10N_SPANISH; language++) {
				assert(l10n_set_language(language) == L10N_OK);
				const char *text = step->localized_text[language];
				assert_production_font_glyphs(text);
				tx_text_layout_info_t layout = {0};
				tx_styled_text_t *message =
				    tx_create_styled_text_box_message(&options, text, &layout);
				assert(message != NULL);
				if (layout.overflowed) {
					fprintf(stderr, "%02d/%s language %d requires %d rows; "
					        "%d fit\n", level_id, step->name, language,
					        layout.required_rows, layout.visible_rows);
				}
				assert(!layout.overflowed);
				assert(message->row_count * text_height <= content.h);
				for (int row = 0; row < message->row_count; row++) {
					assert(message->rows[row].rendered_width <= content.w);
				}
				if (step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
				    step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE) {
					SDL_Rect hint;
					assert(tx_get_bottom_msg_bounds(
					    &options, TX_MSG_CLICKANY, &hint));
					assert(hint.x >= box.x && hint.y >= box.y);
					assert(hint.x + hint.w <= box.x + box.w);
					assert(hint.y + hint.h <= box.y + box.h);
					double body_bottom = content.y +
					    (content.h + message->row_count * text_height) / 2.0;
					if (body_bottom > hint.y) {
						fprintf(stderr,
						        "Tutorial body overlaps dismissal hint: "
						        "%02d/%s language=%d rows=%d content=%d "
						        "text_height=%d hint_y=%d body_bottom=%.1f\n",
						        level_id, step->name, language,
						        message->row_count, content.h, text_height,
						        hint.y, body_bottom);
					}
					assert(body_bottom <= hint.y);
				}
				rows[language] = message->row_count;
				if (rows[language] > maximum_rows[language]) {
					maximum_rows[language] = rows[language];
				}
				if (level_id == 2 &&
				    rows[language] > level_02_maximum_rows[language]) {
					level_02_maximum_rows[language] = rows[language];
				}
				if (level_id == 3 &&
				    rows[language] > level_03_maximum_rows[language]) {
					level_03_maximum_rows[language] = rows[language];
				}
				if (language == L10N_SPANISH &&
				    strlen(text) > longest_spanish) {
					longest_spanish = strlen(text);
					snprintf(longest_name, sizeof(longest_name), "%02d/%s",
					         level_id, step->name);
				}
				if (level_id >= 13 && level_id <= 15 &&
				    language == L10N_SPANISH &&
				    strlen(text) > conditional_control_longest_spanish) {
					conditional_control_longest_spanish = strlen(text);
					snprintf(conditional_control_longest_name,
					         sizeof(conditional_control_longest_name),
					         "%02d/%s", level_id, step->name);
				}
				if (level_id == 2 && language == L10N_SPANISH &&
				    strlen(text) > level_02_longest_spanish) {
					level_02_longest_spanish = strlen(text);
					snprintf(level_02_longest_name,
					         sizeof(level_02_longest_name), "%s",
					         step->name);
				}
				if (level_id == 3 && language == L10N_SPANISH &&
				    strlen(text) > level_03_longest_spanish) {
					level_03_longest_spanish = strlen(text);
					snprintf(level_03_longest_name,
					         sizeof(level_03_longest_name), "%s",
					         step->name);
				}
				tx_free_styled_text(message);
			}
			assert(step->box >= TUTORIAL_BOX_CENTER_UP &&
			       step->box <= TUTORIAL_BOX_INSTRUCTION);
			printf("Tutorial layout %02d/%s: box=%s/%s text=%s "
			       "EN=%d ES=%d capacity=%d overflow=none\n",
			       level_id, step->name, box_names[step->box],
			       step->large_box ? "large" : "standard",
			       step->large_text ? "large" : "standard",
			       rows[L10N_ENGLISH],
			       rows[L10N_SPANISH], visible_row_capacity);
		}
	}
	printf("Tutorial maximum rows: EN=%d ES=%d; longest Spanish: %s (%zu bytes)\n",
	       maximum_rows[L10N_ENGLISH], maximum_rows[L10N_SPANISH],
	       longest_name, longest_spanish);
	printf("Levels 13-15 longest Spanish: %s (%zu bytes)\n",
	       conditional_control_longest_name,
	       conditional_control_longest_spanish);
	printf("Level 02 maximum rows: EN=%d ES=%d; longest Spanish: %s (%zu bytes)\n",
	       level_02_maximum_rows[L10N_ENGLISH],
	       level_02_maximum_rows[L10N_SPANISH], level_02_longest_name,
	       level_02_longest_spanish);
	printf("Level 03 maximum rows: EN=%d ES=%d; longest Spanish: %s (%zu bytes)\n",
	       level_03_maximum_rows[L10N_ENGLISH],
	       level_03_maximum_rows[L10N_SPANISH], level_03_longest_name,
	       level_03_longest_spanish);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_spanish_production_styles(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	struct {
		int level_id;
		const char *step_name;
		const char *prefix;
		SDL_Color color;
	} cases[] = {
		{0, "review_challenge", "@directive ", C_AMBER},
		{0, "objective", "@syntax ", C_TERMINAL_GREEN},
		{0, "explain_missing_output", "@warning ", C_ORANGE},
		{8, "explain_jump_syntax", "@syntax JMP destination", C_TERMINAL_GREEN},
		{8, "select_jump", "@directive Toma JMP", C_AMBER},
		{10, "explain_immediate_addition", "@syntax ADD rax, 5",
		 C_TERMINAL_GREEN},
		{3, "welcome", "ADDRESS 03", C_WHITE},
		{3, "complete_execution", "@directive Prepárate para completar el desafío", C_AMBER},
		{2, "copy_with_two", "@directive para duplicarla", C_AMBER},
		{2, "copy_with_two", "@syntax MOV [ob], rax", C_TERMINAL_GREEN}
	};
	int loaded_level = -1;
	for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		if (loaded_level != cases[index].level_id) {
			assert(tr_load_level(cases[index].level_id));
			loaded_level = cases[index].level_id;
		}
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
static unsigned int header_factory_calls;
static char header_factory_texts[16][128];
static const char *fail_header_factory_text;

static tx_styled_text_t *test_tutorial_body_factory(
	const tx_text_box_options_t *options, const char *text,
	tx_text_layout_info_t *layout)
{
	tutorial_body_factory_calls++;
	if (fail_tutorial_body) return NULL;
	return tx_create_styled_text_box_message(options, text, layout);
}

static texture_array_t *test_tutorial_hint_factory(l10n_language_t language)
{
	tutorial_hint_factory_calls++;
	if (fail_tutorial_hint ||
	    tutorial_hint_factory_calls == tutorial_hint_failure_call) {
		return NULL;
	}
	return tx_create_click_any_message_for_language(language);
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
	assert(tr_load_level(0));
	const tutorial_step_t *step = tr_get_named_step("welcome");
	assert(step != NULL && step->text_message != NULL);
	assert(step->text_dismiss_hint == NULL);
	tr_render_step("welcome");
	assert(step->text_dismiss_hint == NULL);

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	tr_render_step("welcome");
	assert(step->text_revision == l10n_revision());
	assert_selected_tutorial_text(step, L10N_ENGLISH);
	tr_clear();
	tx_destroy_global_msgs();
	l10n_shutdown();
}

static void test_all_tutorial_language_selection(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	reset_tutorial_factories();
	for (int level_id = 0; level_id <= 15; level_id++) {
		assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
		assert(tr_load_level(level_id));
		int count = tr_get_step_count();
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
				assert(!tr_is_active("welcome"));
			}
		}
		reset_tutorial_factories();
	}
	tr_clear();
	tx_destroy_global_msgs();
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
	assert(tr_load_level(0));
	const tutorial_step_t *step = tr_get_named_step("review_challenge");
	assert(step != NULL);
	tr_deactivate("welcome");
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
	assert(!tr_load_level(1));
	assert(tutorial_body_factory_calls == 2);
	assert(tutorial_hint_factory_calls == 2);
	assert(tr_get_named_step("review_challenge") == step);
	assert(step->text_message == committed_body);
	assert(step->text_dismiss_hint == committed_hint);
	assert(!tr_is_active("welcome"));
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

static void test_transactional_tutorial_header_refresh(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(tr_load_level(3));
	const tutorial_step_t *step = tr_get_named_step("complete_execution");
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
	assert(strstr(body, "Complete the challenge") != NULL);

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
	assert(strstr(spanish_body, "Prepárate para completar el desafío") != NULL);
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
	assert(tr_load_level(0));
	tr_deactivate("welcome");
	cs_context_t context = {.code_size = 0, .held_instruction_id = -1};
	const tutorial_step_t *step = tr_update(&context);
	assert(step != NULL && strcmp(step->name, "review_challenge") == 0);
	tx_styled_text_t *body = step->text_message;
	texture_array_t *hint = step->text_dismiss_hint;
	uint64_t english_revision = step->text_revision;
	unsigned int parse_count = tr_get_parse_count_for_testing();
	assert(body != NULL && hint != NULL);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_lookup_key_for_language(
	           L10N_SPANISH, L10N_KEY_MESSAGE_CLICK_ANYWHERE).status ==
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

static void test_level16_legacy_tutorial_stays_english(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	tx_init_global_msgs();
	ms_init_mouse();
	assert(tr_load_level(16));
	const tutorial_step_t *step = tr_get_named_step("welcome");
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
	assert(strstr(rendered, "ADDRESS 10") != NULL);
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

static void assert_runtime_tutorial_switches(const char *name, int arrow,
                                             const ce_session_t *session,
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
		assert(!tr_is_active("welcome"));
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

static void test_approved_tutorial_guidance(void)
{
	assert(tr_load_level(0));
	const tutorial_step_t *objective = tr_get_named_step("objective");
	assert(objective != NULL);
	assert(strcmp(objective->localized_text[L10N_SPANISH],
	              "La ruta de datos completa debe ser\n\n"
	              "@syntax [ib] -> rax -> [ob]") == 0);
	tr_deactivate("welcome");
	tr_deactivate("review_challenge");
	cs_context_t objective_context = {
		.code_size = 0, .held_instruction_id = -1
	};
	assert(tr_update(&objective_context) == objective);
	assert(!ir_get_current_rules()->code_editable);
	assert(objective->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);

	const tutorial_step_t *missing = tr_get_named_step("explain_missing_output");
	assert(missing != NULL);
	assert(strcmp(missing->localized_text[L10N_SPANISH],
	              "@warning Ruta de salida incompleta\n\n"
	              "rax contiene el valor transferido\n\n"
	              "[ob] permanece vacío\n\n"
	              "@directive Selecciona ATRÁS para volver al código y añadir otro MOV") == 0);
	l10n_result_t back = l10n_lookup_key_for_language(
	    L10N_SPANISH, L10N_KEY_NAVIGATION_BACK);
	assert(back.status == L10N_OK && strcmp(back.text, "ATRÁS") == 0);
	cs_context_t error_context = {
		.code_size = 1, .operation_flag = OUTPUT_BUFFER_INCOMPLETE,
		.held_instruction_id = -1
	};
	assert(tr_update(&error_context) == missing);
	const ir_rules_t *rules = ir_get_current_rules();
	assert(!rules->code_editable && rules->code_editable_exception == IR_NO_EXCEPTION);
	assert(!rules->arrange_enabled);
	assert(missing->arrow_count == 1 && missing->arrow_ids[0] == AR_ERROR);
	assert((missing->highlight_targets & TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER) != 0);
	assert((missing->highlight_targets & TUTORIAL_HIGHLIGHT_REGISTERS) != 0);

	assert(tr_load_level(1));
	const tutorial_step_t *review = tr_get_named_step("review_challenge");
	assert(review != NULL);
	assert(strcmp(review->localized_text[L10N_SPANISH],
	              "La secuencia de instrucciones supera el límite de ejecución\n\n"
	              "@directive Revisa el objetivo: reducir la secuencia a dos instrucciones") == 0);
	tr_deactivate("welcome");
	cs_context_t review_context = {
		.code_size = 3, .held_instruction_id = -1
	};
	assert(tr_update(&review_context) == review);
	assert(!ir_get_current_rules()->code_editable);
	assert(review->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert((review->highlight_targets & TUTORIAL_HIGHLIGHT_CHALLENGE) != 0);

	const tutorial_step_t *completion = tr_get_named_step("completion");
	assert(completion != NULL);
	assert(strcmp(completion->localized_text[L10N_SPANISH],
	              "Secuencia de instrucciones completada\n\n"
	              "Has aprendido a eliminar instrucciones, reemplazar operandos "
	              "y reordenar la secuencia") == 0);
	cs_context_t completion_context = {
		.code_size = 2, .operation_flag = MC_WIN, .won = true,
		.held_instruction_id = -1, .first_operand_1_id = -1,
		.first_operand_2_id = -1, .last_operand_1_id = -1,
		.last_operand_2_id = -1, .last_line_state = -1
	};
	assert(tr_update(&completion_context) == completion);
	rules = ir_get_current_rules();
	assert(!rules->code_editable && rules->code_editable_exception == IR_NO_EXCEPTION);
	assert(!rules->arrange_enabled && !rules->delete_enabled);

	assert(tr_load_level(2));
	const tutorial_step_t *plan = tr_get_named_step("plan");
	assert(plan != NULL);
	assert(strcmp(plan->localized_text[L10N_SPANISH],
	              "Un registro conserva su valor entre instrucciones\n\n"
	              "Consume una sola vez el valor de [ib]\n\n"
	              "Escribe el valor de rax en [ob] tres veces") == 0);
	const tutorial_step_t *reuse = tr_get_named_step("review_reuse");
	assert(reuse != NULL);
	assert(strcmp(reuse->localized_text[L10N_SPANISH],
	              "Al ejecutarse, rax conservará el valor leído de [ib]\n\n"
	              "MOV [ob], rax puede reutilizar ese valor\n\n"
	              "El clic derecho duplica una instrucción completa") == 0);
	cs_context_t reuse_context = {
		.code_size = 2,
		.operand_pending = false,
		.playing = false,
		.operation_flag = NO_OPERATION,
		.held_instruction_id = -1
	};
	assert(tr_update(&reuse_context) == reuse);
	rules = ir_get_current_rules();
	assert(!rules->code_editable && !rules->arrange_enabled &&
	       !rules->delete_enabled);
	assert(reuse->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS);
	assert(reuse->arrow_count == 0);
	assert((reuse->highlight_targets & TUTORIAL_HIGHLIGHT_REGISTERS) != 0);
	assert((reuse->highlight_targets & TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER) != 0);
	const tutorial_step_t *level_02_completion =
	    tr_get_named_step("completion");
	assert(level_02_completion != NULL);
	assert(strcmp(level_02_completion->localized_text[L10N_SPANISH],
	              "Secuencia de instrucciones completada\n\n"
	              "La persistencia del registro permitió escribir el valor "
	              "tres veces en el búfer de salida tras consumir un único "
	              "dato de entrada") == 0);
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
	assert(tr_load_level(1));
	tr_deactivate("welcome");
	tr_deactivate("review_challenge");
	ha_begin_frame();
	ha_begin_frame();
	ce_session_t session = {0};
	assert_runtime_tutorial_switches(
	    "select_source_operand", AR_OP2, &session, C_MAGENTA);

	assert(ce_select_operand(program, &session, last, CE_OPERAND_SLOT_2) == CE_OK);
	assert(cw_get_code_line_pending_operand() == last);
	assert_runtime_tutorial_switches(
	    "set_source_to_input", AR_IB, &session, C_RED);
	assert(ce_cancel(&session) == CE_OK);

	code_line_t *held = test_tutorial_code_line(RAX, RAX, 2);
	assert(cp_insert(program, 2, held) == CP_OK);
	lv_set_hold_line(held);
	assert_runtime_tutorial_switches(
	    "delete_last_instruction", AR_DEL, &session, C_MAGENTA);
	lv_set_hold_line(NULL);
	test_approved_tutorial_guidance();

	cp_clear(program);
	first = test_tutorial_code_line(RAX, IB, 0);
	last = test_tutorial_code_line(OB, RAX, 1);
	assert(cp_insert(program, 0, first) == CP_OK);
	assert(cp_insert(program, 1, last) == CP_OK);
	assert(tr_load_level(2));
	tr_deactivate("welcome");
	tr_deactivate("review_reuse");
	ha_begin_frame();
	ha_begin_frame();
	assert_runtime_tutorial_switches(
	    "copy_with_two", AR_CODE, &session, C_MAGENTA);

	vb_value_box_t *second_input = calloc(1, sizeof(*second_input));
	vb_value_box_t *third_input = calloc(1, sizeof(*third_input));
	assert(second_input != NULL && third_input != NULL);
	second_input->value = 19;
	third_input->value = 23;
	List_push(get_input_list(), second_input);
	List_push(get_input_list(), third_input);
	cp_clear(program);
	assert(cp_count(program) == 0);
	assert(tr_load_level(3));
	tr_deactivate("welcome");
	cs_context_t level_03_context = cs_capture_context();
	assert(level_03_context.code_size == 0);
	const tutorial_step_t *overview = tr_update(&level_03_context);
	assert(overview != NULL &&
	       strcmp(overview->name, "complete_execution") == 0);
	assert(!ir_is_code_editable());
	assert(overview->highlight_targets ==
	       (TUTORIAL_HIGHLIGHT_CHALLENGE |
	        TUTORIAL_HIGHLIGHT_INPUT_BUFFER |
	        TUTORIAL_HIGHLIGHT_REGISTERS |
	        TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER));
	assert(overview->highlight_instruction_mask == (1 << MOV));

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
		assert(tr_get_named_step("complete_execution") == overview);
		assert(overview->active && !tr_is_active("welcome"));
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

static void test_tutorial_migration_inventory(void)
{
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	static const int expected_steps_by_level[] = {
		16, 13, 17, 2, 4, 4, 2, 1, 6, 1, 3, 1, 1, 7, 6, 1, 1
	};
	int total_steps = 0;
	int textual_steps = 0;
	int legacy_steps = 0;
	int multilingual_steps = 0;
	int textless_steps = 0;
	for (int level_id = 0; level_id <= 16; level_id++) {
		assert(tr_load_level(level_id));
		assert(tr_get_step_count() == expected_steps_by_level[level_id]);
		int level_legacy_steps = 0;
		int level_multilingual_steps = 0;
		for (int index = 0; index < tr_get_step_count(); index++) {
			const tutorial_step_t *step = tr_get_step(index);
			assert(step != NULL);
			for (int previous = 0; previous < index; previous++) {
				const tutorial_step_t *previous_step = tr_get_step(previous);
				assert(previous_step != NULL);
				assert(strcmp(previous_step->name, step->name) != 0);
			}
			total_steps++;
			if (step->text_representation == TUTORIAL_TEXT_LEGACY) {
				assert(level_id >= 4);
				textual_steps++;
				legacy_steps++;
				level_legacy_steps++;
				printf("Legacy tutorial text: %02d/%s\n",
				       level_id, step->name);
			} else if (step->text_representation ==
			           TUTORIAL_TEXT_MULTILINGUAL) {
				assert(level_id <= 15);
				textual_steps++;
				multilingual_steps++;
				level_multilingual_steps++;
				printf("Multilingual tutorial text: %02d/%s\n",
				       level_id, step->name);
			} else {
				textless_steps++;
			}
		}
		if (level_id <= 15) {
			assert(level_legacy_steps == 0);
			assert(level_multilingual_steps ==
			       expected_steps_by_level[level_id]);
		} else {
			assert(level_multilingual_steps == 0);
			assert(level_legacy_steps == expected_steps_by_level[level_id]);
			assert(level_legacy_steps == 1);
			assert(strcmp(tr_get_step(0)->name, "welcome") == 0);
		}
		if (level_id == 3) {
			assert(level_multilingual_steps == 2);
		}
	}
	assert(total_steps == 86);
	assert(textual_steps == 86);
	assert(legacy_steps == 1);
	assert(multilingual_steps == 85);
	assert(legacy_steps + multilingual_steps == textual_steps);
	assert(textless_steps == 0);
	printf("Tutorial migration inventory: steps=%d textual=%d multilingual=%d legacy=%d textless=%d\n",
	       total_steps, textual_steps, multilingual_steps, legacy_steps,
	       textless_steps);
	tr_clear();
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
	test_bilingual_production_tutorial_step();
	test_tutorial_migration_against_baseline();
	test_level_08_and_10_tutorial_semantics();
	test_level_win_condition_semantics();
	test_conditional_control_flow_tutorial_semantics();
	test_level_04_execution_control_wording();
	test_level_03_tutorial_contract();
	test_tutorial_production_layout();
	test_spanish_production_styles();
	test_tutorial_migration_inventory();
	test_level_challenge_localization();
	test_tutorial_without_localization_then_init();
	test_all_tutorial_language_selection();
	test_transactional_tutorial_refresh();
	test_transactional_tutorial_header_refresh();
	test_missing_tutorial_hint_translation();
	test_level16_legacy_tutorial_stays_english();
	test_runtime_tutorial_state_preservation();

	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("tutorial text tests passed");
	return 0;
}
