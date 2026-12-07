#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <SDL.h>
#include <SDL_ttf.h>

#include "buffers_bf.h"
#include "aux.h"
#include "arrow_ar.h"
#include "draw_dw.h"
#include "file_fl.h"
#include "ui/value_box_vb.h"
#include "code_window_cw.h"
#include "dimensions_dm.h"
#include "gameplay/level_presentation_lp.h"
#include "gameplay/operand_highlights_oh.h"
#include "gameplay/highlight_animation_ha.h"
#include "gameplay/ui_highlight_source.h"
#include "immediates_im.h"
#include "instruction_layout_il.h"
#include "mouse_ms.h"
#include "registers_rg.h"
#include "ui/button_bt.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "test_production_font.h"
#include "tutorial_tr.h"
#include "tutorial_tr_internal.h"
#include "ui/typography_ty.h"
#include "localization_l10n.h"

static void init_test_graphics(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	assert(dm_get_logical_width() == DM_LOGICAL_CANVAS_WIDTH);
	assert(dm_get_logical_height() == DM_LOGICAL_CANVAS_HEIGHT);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
	    0, dm_get_logical_width(), dm_get_logical_height(), 32,
	    SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);
}

static void clear_test_renderer(void)
{
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
	assert(SDL_RenderClear(g_renderer) == 0);
}

static void capture_number_bounds(const SDL_Rect *cells, SDL_Rect *bounds,
								 SDL_Color color)
{
	Uint32 *pixels = malloc((size_t)g_screen->pitch * g_screen->h);
	assert(pixels != NULL);
	assert(SDL_RenderReadPixels(g_renderer, NULL, g_screen->format->format,
	                           pixels, g_screen->pitch) == 0);
	Uint32 expected = SDL_MapRGBA(g_screen->format, color.r, color.g, color.b,
	                             color.a);
	int pitch_pixels = g_screen->pitch / (int)sizeof(*pixels);

	for (int index = 0; index < 20; index++) {
		int min_x = cells[index].x + cells[index].w;
		int min_y = cells[index].y + cells[index].h;
		int max_x = cells[index].x;
		int max_y = cells[index].y;
		for (int y = cells[index].y; y < cells[index].y + cells[index].h; y++) {
			for (int x = cells[index].x; x < cells[index].x + cells[index].w; x++) {
				if (pixels[y * pitch_pixels + x] == expected) {
					if (x < min_x) min_x = x;
					if (y < min_y) min_y = y;
					if (x > max_x) max_x = x;
					if (y > max_y) max_y = y;
				}
			}
		}
		assert(min_x <= max_x && min_y <= max_y);
		bounds[index] = (SDL_Rect){
			.x = min_x,
			.y = min_y,
			.w = max_x - min_x + 1,
			.h = max_y - min_y + 1
		};
	}
	free(pixels);
}

static void test_operand_availability(void)
{
	int register_ids[] = {RAX, RBX};
	operand_availability_t availability = oh_get_operand_availability(
	    NULL, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, true);
	assert(!availability.registers && !availability.input_buffer &&
	       !availability.output_buffer && !availability.immediates);

	instruction_t instruction = {.id = MOV};
	code_line_t line = {.ins = &instruction, .state = MISSING_BOTH};
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, true);
	assert(availability.registers);
	assert(!availability.input_buffer);
	assert(availability.output_buffer);
	assert(!availability.immediates);

	operand_t source = {.id = RAX};
	line.op1 = &source;
	line.state = MISSING_OP2;
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, true);
	assert(availability.registers);
	assert(availability.input_buffer);
	assert(!availability.output_buffer);
	assert(availability.immediates);

	instruction.id = ADD;
	im_set_imm_up_avail(true);
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, im_are_imm_up_available());
	assert(availability.immediates);
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, false);
	assert(!availability.immediates);
	im_set_imm_up_avail(false);
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, im_are_imm_up_available());
	assert(!availability.immediates);
	im_set_imm_up_avail(true);

	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    false, false, false);
	assert(!availability.registers);
	assert(!availability.input_buffer);
	assert(!availability.output_buffer);
	assert(!availability.immediates);

	instruction.id = JMP;
	availability = oh_get_operand_availability(
	    &line, register_ids, sizeof(register_ids) / sizeof(register_ids[0]),
	    true, true, true);
	assert(!availability.registers);
	assert(!availability.input_buffer);
	assert(!availability.output_buffer);
	assert(!availability.immediates);
}

static void test_highlight_source_composition(void)
{
	float progress = -1.0f;
	float limit = dw_get_animation_limit();
	im_set_imm_up_avail(true);
	ha_reset();
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, false);
	assert(!im_are_immediates_highlighted());
	assert(!im_get_highlight_progress(&progress, limit));

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	assert(im_are_immediates_highlighted());
	assert(im_get_highlight_progress(&progress, limit));
	assert(progress == ha_get_progress());
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	assert(!im_are_immediates_highlighted());

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, true);
	assert(im_are_immediates_highlighted());
	assert(im_get_highlight_progress(&progress, limit));
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	assert(im_are_immediates_highlighted());
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	assert(im_are_immediates_highlighted());
	assert(im_get_highlight_progress(&progress, limit));
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, false);
	assert(!im_are_immediates_highlighted());
	assert(!im_get_highlight_progress(&progress, limit));

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, true);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, false);
	assert(im_are_immediates_highlighted());
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	assert(!im_are_immediates_highlighted());
	im_set_imm_up_avail(false);
}

static void test_disabled_highlighting_clears_availability(void)
{
	float progress = 0.0f;
	float animation_limit = (float)dw_get_animation_limit();
	rg_set_register_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, true);
	bf_set_buffer_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, true, true);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, true);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	assert(rg_get_register_highlight_progress(&progress, animation_limit));
	assert(bf_get_input_buffer_highlight_progress(&progress, animation_limit));
	assert(bf_get_output_buffer_highlight_progress(&progress, animation_limit));
	assert(im_are_immediates_highlighted());

	oh_update(false, true);
	assert(!rg_get_register_highlight_progress(&progress, animation_limit));
	assert(!bf_get_input_buffer_highlight_progress(&progress, animation_limit));
	assert(!bf_get_output_buffer_highlight_progress(&progress, animation_limit));
	assert(im_are_immediates_highlighted());

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	assert(!im_are_immediates_highlighted());
}

static void test_stage_button_highlight_sources(void)
{
	float progress = 0.0f;
	float animation_limit = (float)dw_get_animation_limit();
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, STEP, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, FAST, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, STEP, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, FAST, false);

	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, STEP, true);
	assert(sb_get_button_highlight_progress(STEP, &progress, animation_limit));
	assert(!sb_get_button_highlight_progress(FAST, &progress, animation_limit));

	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, FAST, true);
	assert(sb_get_button_highlight_progress(STEP, &progress, animation_limit));
	assert(sb_get_button_highlight_progress(FAST, &progress, animation_limit));

	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, FAST, true);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, STEP, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, FAST, false);
	assert(!sb_get_button_highlight_progress(STEP, &progress, animation_limit));
	assert(sb_get_button_highlight_progress(FAST, &progress, animation_limit));
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_AVAILABILITY, FAST, false);
	assert(!sb_get_button_highlight_progress(FAST, &progress, animation_limit));
}

static void test_code_window_highlight_progress_accessors(void)
{
	float code_progress = -1.0f;
	float challenge_progress = -1.0f;
	float animation_limit = (float)dw_get_animation_limit();
	cw_set_code_box_highlight(false);
	cw_set_challenge_highlight(false);
	assert(!cw_get_code_box_highlight_progress(&code_progress,
	                                         animation_limit));
	assert(!cw_get_challenge_highlight_progress(&challenge_progress,
	                                           animation_limit));
	cw_set_code_box_highlight(true);
	cw_set_challenge_highlight(true);
	assert(!cw_get_code_box_highlight_progress(NULL, animation_limit));
	assert(!cw_get_challenge_highlight_progress(NULL, animation_limit));
	assert(cw_get_code_box_highlight_progress(&code_progress,
	                                         animation_limit));
	assert(cw_get_code_box_highlight_progress(&code_progress,
	                                         animation_limit));
	assert(cw_get_challenge_highlight_progress(&challenge_progress,
	                                           animation_limit));
	assert(cw_get_challenge_highlight_progress(&challenge_progress,
	                                           animation_limit));
	assert(code_progress >= 0.0f && code_progress <= 1.0f);
	assert(challenge_progress >= 0.0f && challenge_progress <= 1.0f);
	assert(!cw_get_code_box_highlight_progress(&code_progress, 0.0f));
	assert(!cw_get_challenge_highlight_progress(&challenge_progress, -1.0f));
	cw_set_code_box_highlight(false);
	cw_set_challenge_highlight(false);
	assert(!cw_get_code_box_highlight_progress(&code_progress,
	                                         animation_limit));
	assert(!cw_get_challenge_highlight_progress(&challenge_progress,
	                                           animation_limit));
}

static void test_tutorial_highlight_parsing(void)
{
	int targets = 0;
	char immediate[] = "immediate";
	assert(tr_parse_highlights(immediate, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_IMMEDIATES);

	char combined[] = "register,immediate";
	assert(tr_parse_highlights(combined, &targets));
	assert(targets == (TUTORIAL_HIGHLIGHT_REGISTERS |
	                   TUTORIAL_HIGHLIGHT_IMMEDIATES));

	char unknown[] = "immedate";
	assert(!tr_parse_highlights(unknown, &targets));
	char zero_flag[] = "zero_flag";
	assert(tr_parse_highlights(zero_flag, &targets));
	assert(targets == TUTORIAL_HIGHLIGHT_ZERO_FLAG);
	char invalid_alias[] = "zf";
	assert(!tr_parse_highlights(invalid_alias, &targets));

	static const char fixture[] =
	    "[tutorial]\nformat = 1\n"
	    "[fixture_immediate]\nbox = center\nheader = none\ndismiss = none\n"
	    "highlight = immediate\ntext_begin\nImmediate fixture\ntext_end\n";
	FILE *stream = tmpfile();
	assert(stream != NULL);
	assert(fwrite(fixture, 1, sizeof(fixture) - 1, stream) == sizeof(fixture) - 1);
	rewind(stream);
	assert(tr_load_tutorial_stream_for_testing(stream,
	                                           "operand-highlight-fixture"));
	fclose(stream);
	const tutorial_step_t *step = tr_get_named_step("fixture_immediate");
	assert(step != NULL);
	assert(step->highlight_targets == TUTORIAL_HIGHLIGHT_IMMEDIATES);
	tr_clear();
}

static void test_layout_invariants(void)
{
	SDL_Rect value_size = vb_get_size();
	SDL_Rect value_text_size = vb_get_text_size();
	assert(value_size.x == 0 && value_size.y == 0);
	assert(value_size.w == 50 && value_size.h == 40);
	assert(value_text_size.x == 0 && value_text_size.y == 0);
	assert(value_text_size.w == 50 && value_text_size.h == 36);
	assert(vb_get_vertical_offset() == 10);
	SDL_Rect code_button_size = cl_get_code_button_size();
	assert(code_button_size.x == 0 && code_button_size.y == 0);
	assert(code_button_size.w == 90 && code_button_size.h == 40);
	SDL_Rect immediate_cell_size = im_get_cell_size();
	assert(immediate_cell_size.x == 0 && immediate_cell_size.y == 0);
	assert(immediate_cell_size.w == 60 && immediate_cell_size.h == 50);
	SDL_Rect modal_button_size = bt_get_modal_button_size();
	assert(modal_button_size.x == 0 && modal_button_size.y == 0);
	assert(modal_button_size.w == 155 && modal_button_size.h == 60);

	SDL_Rect instruction_bounds = il_get_initial_instruction_bounds();
	assert(instruction_bounds.x == 0 && instruction_bounds.y == 225);
	assert(instruction_bounds.w == 170 && instruction_bounds.h == 225);
	SDL_Rect register_size = rg_get_panel_size();
	assert(register_size.x == 0 && register_size.y == 0);
	assert(register_size.w == 250 && register_size.h == 400);
	SDL_Rect code_box = cw_get_stage_code_box();
	SDL_Rect initial_input_bounds = rg_get_initial_input_value_box_bounds();
	assert(initial_input_bounds.x == code_box.x + code_box.w + 190);
	assert(rg_get_input_value_box_bounds().x == -60);
	assert(im_init_imm_assets());
	SDL_Rect initial_grid = im_get_grid_bounds();
	assert(initial_grid.y == 0);
	assert(initial_grid.w == 11 * immediate_cell_size.w);
	assert(initial_grid.h == 2 * immediate_cell_size.h);
	assert(initial_grid.x >= 0 &&
	       initial_grid.x + initial_grid.w <= dm_get_logical_width());
	assert(im_get_imm_value_box_by_id(IMMUP0).box.x == initial_grid.x);
	rg_set_register_box((SDL_Rect){
		.x = code_box.x + code_box.w,
		.y = 0,
		.w = register_size.w,
		.h = register_size.h
	});

	SDL_Rect input_bounds = bf_get_input_buffer_bounds();
	SDL_Rect input_label = bf_get_input_label_anchor();
	SDL_Rect output_bounds = bf_get_output_buffer_bounds();
	SDL_Rect output_label = bf_get_output_label_anchor();
	assert(input_bounds.x == 1400 && input_bounds.y == ty_code_height());
	assert(input_bounds.w == 1000 && input_bounds.h == 75);
	assert(input_label.x == input_bounds.x && input_label.y == 0);
	assert(input_label.w == 0 && input_label.h == ty_code_height());
	assert(output_bounds.x == 1400 && output_bounds.y == 965);
	assert(output_bounds.w == 1000 && output_bounds.h == 75);
	assert(output_label.x == output_bounds.x && output_label.y == 1040);
	assert(output_label.w == 0 && output_label.h == ty_code_height());

	im_destroy_imm_assets();
}

static void test_immediate_grid_geometry_on_canonical_canvas(void)
{
	im_set_imm_up_avail(true);
	assert(im_init_imm_assets());
	im_layout_grid();
	SDL_Rect cell_size = im_get_cell_size();
	SDL_Rect value_size = vb_get_size();
	assert(cell_size.w > value_size.w);
	assert(cell_size.h > value_size.h);

	vb_value_box_t cells[20];
	for (int index = 0; index < 20; index++) {
		cells[index] = im_get_imm_value_box_by_id(IMMUP0 + index);
		assert(cells[index].box.w == cell_size.w);
		assert(cells[index].box.h == cell_size.h);
		assert(cells[index].value == (index <= 10 ? index : 10 - index));
	}
	for (int index = 0; index < 10; index++) {
		assert(cells[index].box.x + cells[index].box.w ==
		       cells[index + 1].box.x);
		assert(cells[index].box.y == cells[index + 1].box.y);
	}
	for (int index = 11; index < 19; index++) {
		assert(cells[index].box.x + cells[index].box.w ==
		       cells[index + 1].box.x);
		assert(cells[index].box.y == cells[index + 1].box.y);
	}
	assert(cells[11].box.x == cells[0].box.x + cell_size.w);
	assert(cells[11].box.y == cells[0].box.y + cell_size.h);
	SDL_Rect grid = im_get_grid_bounds();
	SDL_Rect label = im_get_label_bounds();
	assert(grid.x >= 0 && grid.y >= 0);
	assert(grid.w == 11 * cell_size.w && grid.h == 2 * cell_size.h);
	assert(grid.x + grid.w <= dm_get_logical_width());
	assert(grid.y + grid.h <= dm_get_logical_height());
	assert(cells[0].box.x == grid.x && cells[0].box.y == grid.y);
	assert(cells[10].box.x + cells[10].box.w == grid.x + grid.w);
	assert(cells[11].box.x == cells[0].box.x + cell_size.w);
	assert(cells[11].box.y == cells[0].box.y + cell_size.h);
	assert(cells[19].box.x + cells[19].box.w ==
	       grid.x + 10 * cell_size.w);
	assert(abs(2 * label.x + label.w - (2 * grid.x + grid.w)) <= 1);
	assert(label.y == grid.y + grid.h && label.h == ty_stage_label_height());
	assert(label.w > 0 && label.x >= grid.x && label.x + label.w <= grid.x + grid.w);
	assert(grid.x + grid.w <= dm_get_logical_width());
	assert(grid.x + grid.w - cell_size.w == cells[10].box.x);
	SDL_Rect arrow_size = ar_get_arrow_wh();
	SDL_Rect arrow_bounds = {
		.x = label.x + label.w / 2 - arrow_size.w / 2,
		.y = grid.y + label.h + 2 * value_size.h + arrow_size.h,
		.w = arrow_size.w,
		.h = arrow_size.h
	};
	assert(arrow_bounds.x + arrow_bounds.w / 2 == label.x + label.w / 2);
	printf("immediate geometry: grid=(%d,%d,%d,%d), 0=(%d,%d,%d,%d), "
	       "10=(%d,%d,%d,%d), -1=(%d,%d,%d,%d), -9=(%d,%d,%d,%d), "
	       "label=(%d,%d,%d,%d), arrow=(%d,%d,%d,%d), message-x=%d\n",
	       grid.x, grid.y, grid.w, grid.h,
	       cells[0].box.x, cells[0].box.y, cells[0].box.w, cells[0].box.h,
	       cells[10].box.x, cells[10].box.y, cells[10].box.w, cells[10].box.h,
	       cells[11].box.x, cells[11].box.y, cells[11].box.w, cells[11].box.h,
	       cells[19].box.x, cells[19].box.y, cells[19].box.w, cells[19].box.h,
	       label.x, label.y, label.w, label.h,
	       arrow_bounds.x, arrow_bounds.y, arrow_bounds.w, arrow_bounds.h,
	       grid.x + grid.w - cell_size.w);
	for (int index = 0; index < 20; index++) {
		SDL_Event release = {0};
		release.button.x = cells[index].box.x + cells[index].box.w / 2;
		release.button.y = cells[index].box.y + cells[index].box.h / 2;
		release.button.button = SDL_BUTTON_LEFT;
		release.button.state = SDL_RELEASED;
		ms_init_mouse();
		ms_mouse_button_handler(release);
		assert(im_ms_rel_in_upimm());
		operand_t *selected = im_create_sel_imm_op();
		assert(selected != NULL && selected->id == IMMUP0 + index);
		cl_destroy_operand(selected);
	}
	SDL_Event stale_release = {0};
	stale_release.button.x = -30;
	stale_release.button.y = 25;
	stale_release.button.button = SDL_BUTTON_LEFT;
	stale_release.button.state = SDL_RELEASED;
	ms_init_mouse();
	ms_mouse_button_handler(stale_release);
	assert(!im_ms_rel_in_upimm());
	im_destroy_imm_assets();
	assert(im_init_imm_assets());
	assert(im_get_imm_value_box_by_id(IMMUP0).box.x ==
	       im_get_grid_bounds().x);
	SDL_Rect cell_rects[20];
	SDL_Rect normal_bounds[20];
	SDL_Rect repeated_normal_bounds[20];
	SDL_Rect normal_frames[20];
	SDL_Rect highlighted_frames[20];
	SDL_Rect highlighted_bounds[20];
	SDL_Rect restored_bounds[20];
	for (int index = 0; index < 20; index++) {
		cell_rects[index] = cells[index].box;
	}

	SDL_Event release = {0};
	release.button.x = cells[19].box.x + cells[19].box.w - 2;
	release.button.y = cells[19].box.y + cells[19].box.h - 2;
	release.button.button = SDL_BUTTON_LEFT;
	release.button.state = SDL_RELEASED;
	ms_init_mouse();
	ms_mouse_button_handler(release);
	assert(im_ms_rel_in_upimm());

	im_set_imm_up_avail(true);
	clear_test_renderer();
	im_draw_imm((float)dw_get_animation_limit());
	capture_number_bounds(cell_rects, normal_bounds, C_WHITE);
	capture_number_bounds(cell_rects, normal_frames, C_GREY);
	clear_test_renderer();
	im_draw_imm((float)dw_get_animation_limit());
	capture_number_bounds(cell_rects, repeated_normal_bounds, C_WHITE);
	for (int index = 0; index < 20; index++) {
		assert(normal_bounds[index].w == repeated_normal_bounds[index].w);
		assert(normal_bounds[index].h == repeated_normal_bounds[index].h);
	}

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	clear_test_renderer();
	ha_reset();
	ha_begin_frame();
	im_draw_imm((float)dw_get_animation_limit());
	float immediate_progress = -1.0f;
	float animation_limit = (float)dw_get_animation_limit();
	assert(im_get_highlight_progress(&immediate_progress, animation_limit));
	assert(fabsf(immediate_progress) < 0.00001f);
	float repeated_progress = -1.0f;
	assert(im_get_highlight_progress(&repeated_progress, animation_limit));
	assert(fabsf(immediate_progress - repeated_progress) < 0.00001f);
	clear_test_renderer();
	ha_begin_frame();
	im_draw_imm((float)dw_get_animation_limit());
	assert(im_get_highlight_progress(&immediate_progress, animation_limit));
	assert(fabsf(immediate_progress -
	             dw_pulse_progress((float)dw_get_animation_step(),
	                               animation_limit)) < 0.00001f);
	capture_number_bounds(cell_rects, highlighted_bounds, C_WHITE);
	capture_number_bounds(cell_rects, highlighted_frames, C_GREY);
	for (int index = 0; index < 20; index++) {
		vb_value_box_t current = im_get_imm_value_box_by_id(IMMUP0 + index);
		assert(current.box.x == cell_rects[index].x);
		assert(current.box.y == cell_rects[index].y);
		assert(current.box.w == cell_rects[index].w);
		assert(current.box.h == cell_rects[index].h);
		assert(SDL_RectEquals(&highlighted_frames[index], &normal_frames[index]));
		assert(SDL_RectEquals(&highlighted_frames[index], &cell_rects[index]));
		assert(highlighted_bounds[index].x > cell_rects[index].x);
		assert(highlighted_bounds[index].y > cell_rects[index].y);
		assert(highlighted_bounds[index].x + highlighted_bounds[index].w <
		       cell_rects[index].x + cell_rects[index].w);
		assert(highlighted_bounds[index].y + highlighted_bounds[index].h <
		       cell_rects[index].y + cell_rects[index].h);
		assert(highlighted_bounds[index].w >= normal_bounds[index].w);
		assert(highlighted_bounds[index].h >= normal_bounds[index].h);
	}

	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	assert(!im_get_highlight_progress(&immediate_progress, animation_limit));
	clear_test_renderer();
	im_draw_imm((float)dw_get_animation_limit());
	capture_number_bounds(cell_rects, restored_bounds, C_WHITE);
	for (int index = 0; index < 20; index++) {
		assert(restored_bounds[index].w == normal_bounds[index].w);
		assert(restored_bounds[index].h == normal_bounds[index].h);
	}
	im_destroy_imm_assets();
}

static void test_operand_highlight_configuration(void)
{
	assert(!lp_are_operand_highlights_enabled());
	assert(lp_are_step_controls_enabled());
	lp_configure(false, false, false, false, true, false);
	assert(lp_are_operand_highlights_enabled());
	assert(!lp_are_step_controls_enabled());
	lp_configure(false, false, false, false, false, true);
	assert(!lp_are_operand_highlights_enabled());
	assert(lp_are_step_controls_enabled());
}

static void test_saved_operand_states(void)
{
	static const struct {
		const char *text;
		int state;
		int first;
		int second;
	} cases[] = {
		{"MOV rax IMMUP7", COMPLETE, RAX, IMMUP7},
		{"MOV rax _", MISSING_OP2, RAX, NO_OPERAND},
		{"MOV _ IMMUP7", MISSING_OP1, NO_OPERAND, IMMUP7},
		{"MOV _ _", MISSING_BOTH, NO_OPERAND, NO_OPERAND}
	};
	cw_create_code_list();
	cw_init_code_window_texture();
	for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		char text[32];
		snprintf(text, sizeof(text), "%s", cases[index].text);
		cw_add_saved_line(text);
			assert(cp_count(cw_get_code_program()) == 1);
			code_line_t *line = cp_get(cw_get_code_program(), 0);
			assert(line->state == cases[index].state);
			assert((line->op1 == NULL ? NO_OPERAND : line->op1->id) == cases[index].first);
			assert((line->op2 == NULL ? NO_OPERAND : line->op2->id) == cases[index].second);
		cw_clear_code_list();
	}
	cw_destroy_code_window_assets();
}

static void test_shared_jump_target_deletion_characterization(void)
{
	cw_create_code_list();
	cw_init_code_window_texture();
	char first_jump_text[] = "JMP 2";
	char second_jump_text[] = "JMP 2";
	char label_text[] = "line 1";
	cw_add_saved_line(first_jump_text);
	cw_add_saved_line(second_jump_text);
	cw_add_saved_line(label_text);
	cw_update_saved_jump_instructions();

	code_line_t *first_jump = cp_get(cw_get_code_program(), 0);
	code_line_t *second_jump = cp_get(cw_get_code_program(), 1);
	code_line_t *shared_label = cp_get(cw_get_code_program(), 2);
	assert(first_jump->op1->jptr == shared_label);
	assert(second_jump->op1->jptr == shared_label);

	cw_player_holding_instruction(first_jump, false, true);

	assert(cp_count(cw_get_code_program()) == 1);
	assert(cp_get(cw_get_code_program(), 0) == second_jump);
	assert(second_jump->op1 == NULL);
	assert(second_jump->state == MISSING_OP1);
	cw_destroy_code_window_assets();
}

static void test_positional_jump_save_round_trip(void)
{
	cw_create_code_list();
	cw_init_code_window_texture();
	char forward_jump[] = "JMP 2";
	char incomplete_move[] = "MOV rax _";
	char label[] = "line 1";
	char backward_jump[] = "JMP 2";
	cw_add_saved_line(forward_jump);
	cw_add_saved_line(incomplete_move);
	cw_add_saved_line(label);
	cw_add_saved_line(backward_jump);
	cw_update_saved_jump_instructions();

	FILE *fixture = tmpfile();
	assert(fixture != NULL);
	write_player_code_to_file(fixture);
	assert(fflush(fixture) == 0);
	assert(fseek(fixture, 0, SEEK_SET) == 0);
	cw_clear_code_list();

	char saved_line[128];
	while (fgets(saved_line, sizeof(saved_line), fixture) != NULL) {
		saved_line[strcspn(saved_line, "\n")] = '\0';
		cw_add_saved_line(saved_line);
	}
	assert(!ferror(fixture));
	assert(fclose(fixture) == 0);
	cw_update_saved_jump_instructions();

	code_line_t *target = cp_get(cw_get_code_program(), 2);
	assert(target->ins->id == LABEL);
	assert(target->label_identity != 0);
	assert(cp_get(cw_get_code_program(), 0)->op1->jptr == target);
	assert(cp_get(cw_get_code_program(), 3)->op1->jptr == target);
	assert(cp_get(cw_get_code_program(), 0)->op1->target_label_identity ==
	       target->label_identity);
	assert(cp_get(cw_get_code_program(), 3)->op1->target_label_identity ==
	       target->label_identity);
	assert(cp_get(cw_get_code_program(), 0)->op1->id == 2);
	assert(cp_get(cw_get_code_program(), 3)->op1->id == 2);
	assert(cp_get(cw_get_code_program(), 1)->state == MISSING_OP2);
	assert(cp_get(cw_get_code_program(), 1)->op2 == NULL);
	cw_destroy_code_window_assets();
}

static void test_reorder_preserves_saved_jump_target(void)
{
	cw_create_code_list();
	cw_init_code_window_texture();
	cw_set_scroll_box((SDL_Rect){.x = 0, .y = 0, .w = 1920, .h = 1080});
	char jump_text[] = "JMP 2";
	char move_text[] = "MOV rax _";
	char label_text[] = "line 1";
	cw_add_saved_line(jump_text);
	cw_add_saved_line(move_text);
	cw_add_saved_line(label_text);
	cw_update_saved_jump_instructions();

	code_line_t *jump = cp_get(cw_get_code_program(), 0);
	code_line_t *moved_line = cp_get(cw_get_code_program(), 1);
	code_line_t *target = cp_get(cw_get_code_program(), 2);
	assert(jump->op1->jptr == target);
	uint64_t target_identity = target->label_identity;
	assert(target_identity != 0);
	int previous_target_position = jump->op1->id;
	SDL_Event motion = {0};
	motion.motion.x = 400;
	motion.motion.y = target->ins->b->r.y + target->ins->b->r.h + 5;
	ms_mouse_motion_handler(motion);
	cw_player_holding_instruction(moved_line, true, true);

	assert(cp_get(cw_get_code_program(), 1) == target);
	assert(jump->op1->jptr == target);
	assert(target->label_identity == target_identity);
	assert(jump->op1->target_label_identity == target_identity);
	assert(jump->op1->id == cp_index_of(cw_get_code_program(), target));
	assert(jump->op1->id != previous_target_position);
	cw_destroy_code_window_assets();
}

static void test_repeated_code_window_lifecycle(void)
{
	for (int cycle = 0; cycle < 3; cycle++) {
		cw_create_code_list();
			assert(cp_count(cw_get_code_program()) == 0);
		cw_clear_code_list();
			assert(cp_count(cw_get_code_program()) == 0);
		cw_destroy_code_window_assets();
	}
}

static void reset_highlight_fixture(void)
{
	tr_clear();
	oh_clear();
	const ui_highlight_source_t sources[] = {
		UI_HIGHLIGHT_SOURCE_TUTORIAL, UI_HIGHLIGHT_SOURCE_AVAILABILITY
	};
	for (size_t index = 0; index < sizeof(sources) / sizeof(sources[0]); index++) {
		rg_set_register_highlight_source(sources[index], false);
		rg_set_zero_flag_highlight_source(sources[index], false);
		bf_set_buffer_highlight_source(sources[index], false, false);
		im_set_highlight_source(sources[index], false);
		sb_set_highlight_source(sources[index], STEP, false);
		sb_set_highlight_source(sources[index], FAST, false);
	}
	im_set_imm_up_avail(false);
	cw_set_code_box_highlight(false);
	cw_set_challenge_highlight(false);
	lp_configure(false, false, false, false, false, true);
	ha_reset();
	ms_init_mouse();
}

static void run_isolated_test(void (*test)(void))
{
	reset_highlight_fixture();
	test();
	reset_highlight_fixture();
}

int main(void)
{
	init_test_graphics();
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	const int numbers[] = {INT_MIN, INT_MAX, NO_VALUE, -1, 0, 1, 100};
	for (size_t index = 0; index < sizeof(numbers) / sizeof(numbers[0]); index++) {
		char expected[32];
		if (numbers[index] == NO_VALUE) {
			snprintf(expected, sizeof(expected), "-");
		} else {
			snprintf(expected, sizeof(expected), "%d", numbers[index]);
		}
		char *actual = ax_number_to_string(numbers[index]);
		assert(actual != NULL && strcmp(actual, expected) == 0);
		free(actual);
	}
	run_isolated_test(test_saved_operand_states);
	run_isolated_test(test_shared_jump_target_deletion_characterization);
	run_isolated_test(test_positional_jump_save_round_trip);
	run_isolated_test(test_reorder_preserves_saved_jump_target);
	test_repeated_code_window_lifecycle();
	run_isolated_test(test_operand_availability);
	run_isolated_test(test_highlight_source_composition);
	run_isolated_test(test_disabled_highlighting_clears_availability);
	run_isolated_test(test_stage_button_highlight_sources);
	run_isolated_test(test_code_window_highlight_progress_accessors);
	run_isolated_test(test_operand_highlight_configuration);
	run_isolated_test(test_tutorial_highlight_parsing);
	run_isolated_test(test_layout_invariants);
	test_immediate_grid_geometry_on_canonical_canvas();
	reset_highlight_fixture();
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("operand highlight tests passed");
	return 0;
}
