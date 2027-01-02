#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arrow_ar.h"
#include "aux.h"
#include "buffers_bf.h"
#include "code_edit_ce.h"
#include "code_program_cp.h"
#include "code_window_cw.h"
#include "dimensions_dm.h"
#include "electron_fx.h"
#include "file_fl.h"
#include "game_mechanics_mc.h"
#include "gameplay/headless_execution_hx.h"
#include "gameplay/validation_vd.h"
#include "gameplay/code_state_cs.h"
#include "gameplay/level_presentation_lp.h"
#include "gameplay/win_condition_wc.h"
#include "immediates_im.h"
#include "instruction_window_iw.h"
#include "level_config.h"
#include "levels_lv.h"
#include "localization_l10n.h"
#include "mouse_ms.h"
#include "registers_rg.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "stages.h"
#include "test_production_font.h"
#include "text_tx.h"
#include "tutorial_tr.h"
#include "ui/escape_menu_em.h"
#include "ui/instruction_feedback_if.h"
#include "ui/reset_menu_rm.h"
#include "ui/run_result_rr.h"
#include "ui/tutorial_review_trv.h"

extern operand_t *input_buffer;
extern operand_t *output_buffer;
extern texture_t *input_text;
extern texture_t *output_text;

#include "../source/level_config.c"
#include "../source/stage_buttons_sb.c"

static int test_button_id = INVALID;
static run_result_action_t next_result = RUN_RESULT_ACTION_NONE;
static int unlock_count;
static int execution_call_count;
static bool reset_requested;

static bool test_stage_button_clicked(void)
{
	return test_button_id != INVALID && ms_left_pressed() &&
	       !sb_chk_rst_esc_menu_active() &&
	       (test_button_id != STEP && test_button_id != FAST
	            ? true : sb_are_step_btns_avail());
}

static run_result_action_t test_result_action(int operation_id)
{
	(void)operation_id;
	run_result_action_t result = next_result;
	next_result = RUN_RESULT_ACTION_NONE;
	return result;
}

static bool test_reset_menu_buttons(bool active)
{
	(void)active;
	bool confirmed = reset_requested;
	reset_requested = false;
	return confirmed;
}

static int validation_advance_count;
static vd_counterexample_t last_counterexample;

static vd_status_t test_validation_advance(vd_session_t *session,
                                           int step_quota)
{
	validation_advance_count++;
	vd_status_t status = vd_advance(session, step_quota);
	if (status == VD_COUNTEREXAMPLE) {
		last_counterexample = session->counterexample;
	}
	return status;
}

static void test_run_code(void)
{
	execution_call_count++;
	mc_run_code();
}

static void test_unlock_level(int player, int level)
{
	(void)player;
	(void)level;
	unlock_count++;
}

static fx_electron_t *test_electron_create(SDL_Renderer *renderer, int width,
                                           int height, const char *path)
{
	(void)renderer;
	(void)width;
	(void)height;
	(void)path;
	return NULL;
}

static void test_electron_update(fx_electron_t *electron, float delta)
{
	(void)electron;
	(void)delta;
}

static void test_electron_render(fx_electron_t *electron,
                                 SDL_Renderer *renderer)
{
	(void)electron;
	(void)renderer;
}

static void test_electron_destroy(fx_electron_t *electron)
{
	(void)electron;
}

static void test_tutorial_render(int level)
{
	(void)level;
	if (!sb_chk_rst_esc_menu_active()) tr_render_current();
}

#define SDL_GetTicks64() ((Uint64)0)
#define fx_electron_create test_electron_create
#define fx_electron_update test_electron_update
#define fx_electron_render test_electron_render
#define aa_electron_fx_destroy test_electron_destroy
#define sb_chck_rel_ret_btn() false
#define sb_chk_rel_rst_btn() false
#define sb_chk_rel_tutorial_btn() false
#define sb_chk_hov_rst_ret_btns() false
#define sb_chk_click_stage_btn() test_stage_button_clicked()
#define identify_clicked_stage_button() test_button_id
#define rm_chk_rst_menu_btns(active) test_reset_menu_buttons(active)
#define rm_render_rst_menu(active) ((void)(active))
#define em_render_escape_menu(active) ((void)(active))
#define ifb_update(enabled) ((void)(enabled), false)
#define ifb_is_active() false
#define ifb_draw() ((void)0)
#define rr_update test_result_action
#define rr_render(operation_id) ((void)(operation_id))
#define iw_draw_ins_box() ((void)0)
#define cw_draw_code_window() ((void)0)
#define im_draw_imm(limit) ((void)(limit))
#define ar_display_arrow(arrow, limit) ((void)(arrow), (void)(limit))
#define rg_draw_registers(limit) ((void)(limit))
#define mc_draw_avatar() ((void)0)
#define sb_draw_ret_btn() ((void)0)
#define sb_draw_rst_btn() ((void)0)
#define sb_draw_tutorial_review_btn() ((void)0)
#define lv_level_drawings test_tutorial_render
#define mc_run_code test_run_code
#define fl_enable_next_level test_unlock_level
#define vd_advance test_validation_advance
#define fl_save_level(player, level) ((void)(player), (void)(level))
/* One step per frame keeps validation observable across frames. */
#define STAGE_VALIDATION_STEPS_PER_FRAME 1
#include "../source/stages.c"
#undef vd_advance

enum { EXECUTION_FRAME_LIMIT = 4096 };

static void frame(int level)
{
	assert(stage_level(level) == LV_PLAY_LEVEL);
	ms_reset_mouse_values();
}

static void press(int level, int button)
{
	test_button_id = button;
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_PRESSED;
	ms_mouse_button_handler(event);
	frame(level);
	test_button_id = INVALID;
}

static void sort_program(void)
{
	for (int frame_index = 0;
	     frame_index < EXECUTION_FRAME_LIMIT && !cw_check_code_sorted();
	     frame_index++) {
		cw_sort_code();
	}
	assert(cw_check_code_sorted());
}

static void add_line(const char *text)
{
	char line[64];
	assert(strlen(text) < sizeof(line));
	strcpy(line, text);
	int count = cp_count(cw_get_code_program());
	cw_add_saved_line(line);
	assert(cp_count(cw_get_code_program()) == count + 1);
	sort_program();
}

static void assert_input_values_initialized(void)
{
	LIST_FOREACH(get_input_list(), first, next, node) {
		vb_value_box_t *value = node->value;
		assert(value != NULL && value->visible_box);
	}
}

static void initialize_level(int level)
{
	ms_init_mouse();
	tr_set_tutorials_enabled(true);
	bf_create_input_list();
	bf_create_output_list();
	assert(wc_create_expected_output());
	cw_create_code_list();
	SDL_Rect code_box = cw_get_stage_code_box();
	cw_set_code_box(code_box);
	cw_set_scroll_box(code_box);
	SDL_Rect register_size = rg_get_panel_size();
	rg_set_register_box((SDL_Rect){
		.x = code_box.x + code_box.w,
		.y = register_size.y,
		.w = register_size.w,
		.h = register_size.h
	});
	assert(lc_load_level(level) == SUCCESS);
	g_stage_buttons_visible = false;
	sb_handle_screen_resize();
	assert_input_values_initialized();
	LIST_FOREACH(rg_get_register_list(), first, next, node) {
		reg_t *reg = node->value;
		assert(reg != NULL && reg->value.type == NOT_ASSIGNED &&
		       reg->value.visible_box);
	}
	rg_init_flag_and_vboxes();
	mc_init_avatar();
	mc_start_execution(false);
	mc_set_step_ended(false);
	mc_set_run_ended(false);
	mc_reset_invalid_operation_flag();
	assert(tr_load_level(level));
	unlock_count = 0;
	execution_call_count = 0;
	reset_requested = false;
}

static void return_from_result(int level)
{
	assert(mc_get_operation_flag() != NO_OPERATION);
	next_result = RUN_RESULT_ACTION_BACK;
	frame(level);
	assert(mc_get_operation_flag() == NO_OPERATION);
	assert_input_values_initialized();
}

static void destroy_level_fixture(int level)
{
	if (mc_get_operation_flag() != NO_OPERATION) return_from_result(level);
	tr_set_tutorials_enabled(false);
	cw_clear_code_list();
	press(level, STOP);
	tr_clear();
	mc_destroy_avatar_textures();
	rg_destroy_value_boxes();
	rg_destroy_register_list();
	iw_destroy_instruction_list();
	cw_destroy_code_window_assets();
	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
}

static void advance_until_line_executed(int level, int index)
{
	code_line_t *line = cp_get(cw_get_code_program(), index);
	assert(line != NULL);
	for (int frame_index = 0;
	     frame_index < EXECUTION_FRAME_LIMIT && line->state != EXECUTED &&
	         mc_get_operation_flag() == NO_OPERATION;
	     frame_index++) {
		frame(level);
	}
	assert(line->state == EXECUTED);
}

static void advance_until_result(int level)
{
	for (int frame_index = 0;
	     frame_index < EXECUTION_FRAME_LIMIT &&
	         mc_get_operation_flag() == NO_OPERATION;
	     frame_index++) {
		frame(level);
	}
	assert(mc_get_operation_flag() != NO_OPERATION);
}

static void test_level_zero_execution(int button)
{
	initialize_level(LV_LEVEL_0);
	tr_set_tutorials_enabled(false);
	add_line("MOV rax [ib]");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, button);
	advance_until_line_executed(LV_LEVEL_0, 0);
	if (button != STEP) advance_until_result(LV_LEVEL_0);
	assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);

	return_from_result(LV_LEVEL_0);
	add_line("MOV [ob] rax");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, button);
	if (button == STEP) {
		advance_until_line_executed(LV_LEVEL_0, 0);
		assert(mc_get_operation_flag() == NO_OPERATION);
		assert(cp_get(cw_get_code_program(), 1)->state == COMPLETE);
		press(LV_LEVEL_0, STEP);
	}
	advance_until_result(LV_LEVEL_0);
	assert(mc_get_operation_flag() == MC_WIN);
	assert(wc_is_satisfied());
	frame(LV_LEVEL_0);
	assert(unlock_count == 1);
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_introductory_configuration(void)
{
	for (int level = LV_LEVEL_0; level <= LV_LEVEL_3; level++) {
		initialize_level(level);
		assert(lp_are_step_controls_enabled());
		frame(level);
		assert(sb_are_step_btns_avail());
		assert(sb_get_sb_rect(STEP).y == sb_get_stage_btns().y);
		assert(sb_get_sb_rect(FAST).y == sb_get_stage_btns().y);
		tr_set_tutorials_enabled(false);
		frame(level);
		assert(sb_are_step_btns_avail());
		press(level, STEP);
		assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);
		return_from_result(level);
		tr_set_tutorials_enabled(true);
		assert(em_init_escape_menu(NULL));
		em_toggle_escape_menu();
		frame(level);
		assert(sb_are_step_btns_avail());
		press(level, FAST);
		assert(mc_get_operation_flag() == NO_OPERATION);
		em_toggle_escape_menu();
		frame(level);
		assert(sb_are_step_btns_avail());
		em_destroy_escape_menu();
		destroy_level_fixture(level);
	}

	initialize_level(LV_LEVEL_1);
	lv_init_stage_code(LV_LEVEL_1);
	frame(LV_LEVEL_1);
	assert(cp_count(cw_get_code_program()) == 3);
	assert(sb_get_sb_rect(STEP).y == sb_get_stage_btns().y);
	assert(sb_get_sb_rect(FAST).y == sb_get_stage_btns().y);
	press(LV_LEVEL_1, FAST);
	assert(mc_get_operation_flag() == NO_OPERATION);
	destroy_level_fixture(LV_LEVEL_1);

	initialize_level(LV_LEVEL_4);
	frame(LV_LEVEL_4);
	assert(!lp_are_controls_visible_when_empty());
	assert(sb_get_sb_rect(STEP).y == get_hidden_stage_buttons_y());
	assert(sb_get_sb_rect(FAST).y == get_hidden_stage_buttons_y());
	destroy_level_fixture(LV_LEVEL_4);
}

static void test_optional_controls_configuration_validation(void)
{
	level_config_t config = {
	    .step_controls_enabled_set = true,
	    .immediates_visible_set = true,
	    .register_hints_enabled_set = true,
	    .buffer_hints_enabled_set = true,
	    .immediate_hints_enabled_set = true,
	    .flag_boxes_visible_set = true
	};
	assert(validate_ui_properties(LV_LEVEL_0, &config));
	assert(!config.controls_visible_when_empty);
	char key[] = "ui.controls_visible_when_empty";
	char enabled[] = "true";
	char disabled[] = "false";
	char invalid[] = "yes";
	parse_level_config_property(&config, key, enabled);
	assert(config.controls_visible_when_empty &&
	       validate_ui_properties(LV_LEVEL_0, &config));
	parse_level_config_property(&config, key, disabled);
	assert(!config.controls_visible_when_empty &&
	       validate_ui_properties(LV_LEVEL_0, &config));
	parse_level_config_property(&config, key, invalid);
	assert(!validate_ui_properties(LV_LEVEL_0, &config));
}

static void test_empty_and_pending_programs(void)
{
	initialize_level(LV_LEVEL_0);
	tr_set_tutorials_enabled(false);
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, INVALID);

	const int buttons[] = {STEP, FAST};
	for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
	     index++) {
		press(LV_LEVEL_0, buttons[index]);
		assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);
		int calls_after_error = execution_call_count;
		frame(LV_LEVEL_0);
		assert(execution_call_count == calls_after_error);
		assert(cp_count(cw_get_code_program()) == 0);
		return_from_result(LV_LEVEL_0);
	}

	const char *incomplete[] = {"MOV _ _", "MOV rax _"};
	for (size_t line_index = 0;
	     line_index < sizeof(incomplete) / sizeof(incomplete[0]); line_index++) {
		add_line(incomplete[line_index]);
		code_line_t *line = cp_get(cw_get_code_program(), 0);
		assert(line != NULL && ce_has_pending_operand(
		    cw_get_code_program(), CE_PENDING_ANY));
		int state = line->state;
		operand_t *first = line->op1;
		operand_t *second = line->op2;
		for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
		     index++) {
			press(LV_LEVEL_0, buttons[index]);
			assert(mc_get_operation_flag() == NO_OPERATION);
			assert(!mc_is_executing());
			assert(line->state == state && line->op1 == first &&
			       line->op2 == second);
		}
		cw_clear_code_list();
	}
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_other_intro_execution_modes(void)
{
	const int buttons[] = {PLAY, FAST, STEP};
	for (int level = LV_LEVEL_1; level <= LV_LEVEL_3; level++) {
		for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
		     index++) {
			initialize_level(level);
			tr_set_tutorials_enabled(false);
			int line_count = level == LV_LEVEL_1 ? 2 :
			                 level == LV_LEVEL_2 ? 4 : 6;
			for (int line_index = 0; line_index < line_count; line_index++) {
				bool load_input = line_index == 0 ||
				                  (level == LV_LEVEL_3 && line_index % 2 == 0);
				add_line(load_input ? "MOV rax [ib]" : "MOV [ob] rax");
			}
			frame(level);
			if (buttons[index] == STEP) {
				for (int line_index = 0; line_index < line_count; line_index++) {
					press(level, STEP);
					advance_until_line_executed(level, line_index);
					if (line_index + 1 < line_count) {
						assert(mc_get_operation_flag() == NO_OPERATION);
					}
				}
			} else {
				press(level, buttons[index]);
			}
			advance_until_result(level);
			assert(mc_get_operation_flag() == MC_WIN && wc_is_satisfied());
			frame(level);
			assert(unlock_count == 1);
			destroy_level_fixture(level);
		}
	}
}

static void test_empty_programs_on_other_levels(void)
{
	const int buttons[] = {STEP, FAST};
	for (int level = LV_LEVEL_1; level <= LV_LEVEL_3; level++) {
		initialize_level(level);
		tr_set_tutorials_enabled(false);
		frame(level);
		for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
		     index++) {
			press(level, buttons[index]);
			assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);
			frame(level);
			assert(cp_count(cw_get_code_program()) == 0);
			return_from_result(level);
		}
		destroy_level_fixture(level);
	}
}

static void test_execution_mode_transitions(void)
{
	initialize_level(LV_LEVEL_0);
	tr_set_tutorials_enabled(false);
	add_line("MOV rax [ib]");
	add_line("MOV [ob] rax");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, STEP);
	code_line_t *first = cp_get(cw_get_code_program(), 0);
	assert(first != NULL && first->state == IN_EXECUTION);
	int normal_delta = ax_get_move_delta();
	press(LV_LEVEL_0, FAST);
	assert(mc_is_executing() && ax_get_move_delta() > normal_delta);
	assert(cp_get(cw_get_code_program(), 0) == first);
	press(LV_LEVEL_0, STEP);
	assert(!mc_is_executing() && ax_get_move_delta() == normal_delta);
	assert(cp_get(cw_get_code_program(), 0) == first);
	press(LV_LEVEL_0, PLAY);
	assert(mc_is_executing() && ax_get_move_delta() == normal_delta);
	assert(cp_get(cw_get_code_program(), 0) == first);
	advance_until_result(LV_LEVEL_0);
	assert(mc_get_operation_flag() == MC_WIN && wc_is_satisfied());
	assert(unlock_count == 1);
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_step_operation_error_and_retry(void)
{
	initialize_level(LV_LEVEL_0);
	tr_set_tutorials_enabled(false);
	add_line("MOV [ob] rax");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, STEP);
	advance_until_result(LV_LEVEL_0);
	assert(mc_get_operation_flag() == REG_VALUE_INVALID);
	code_line_t *line = cp_get(cw_get_code_program(), 0);
	assert(line != NULL && line->state == IN_EXECUTION);
	int calls_after_error = execution_call_count;
	frame(LV_LEVEL_0);
	frame(LV_LEVEL_0);
	assert(execution_call_count == calls_after_error);
	assert(line->state == IN_EXECUTION);
	return_from_result(LV_LEVEL_0);
	assert(line->state == COMPLETE);
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_restart_clears_program(void)
{
	initialize_level(LV_LEVEL_0);
	tr_set_tutorials_enabled(false);
	add_line("MOV rax [ib]");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, STEP);
	advance_until_result(LV_LEVEL_0);
	frame(LV_LEVEL_0);
	return_from_result(LV_LEVEL_0);

	reset_requested = true;
	frame(LV_LEVEL_0);
	assert(cp_count(cw_get_code_program()) == 0);
	assert(mc_get_operation_flag() == NO_OPERATION);
	assert(!tr_are_tutorials_enabled());
	assert(sb_are_step_btns_avail());
	assert(sb_get_sb_rect(STEP).y == sb_get_stage_btns().y);
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_backward_jump_is_not_completed(void)
{
	initialize_level(LV_LEVEL_8);
	tr_set_tutorials_enabled(false);
	add_line("line 1");
	add_line("JMP 0");
	cw_update_saved_jump_instructions();
	code_line_t *label = cp_get(cw_get_code_program(), 0);
	code_line_t *jump = cp_get(cw_get_code_program(), 1);
	assert(label != NULL && jump != NULL && jump->state == COMPLETE);
	frame(LV_LEVEL_8);
	press(LV_LEVEL_8, STEP);
	bool label_executed = label->state == EXECUTED;
	bool jumped_back = false;
	for (int frame_index = 0;
	     frame_index < EXECUTION_FRAME_LIMIT && !jumped_back; frame_index++) {
		frame(LV_LEVEL_8);
		assert(mc_get_operation_flag() == NO_OPERATION);
		assert(!mc_get_run_ended());
		if (label->state == EXECUTED) label_executed = true;
		if (label_executed && label->state == COMPLETE) jumped_back = true;
	}
	assert(jumped_back);
	destroy_level_fixture(LV_LEVEL_8);
}

static void force_stop_first_inputs(void)
{
	bool is_first = true;
	LIST_FOREACH(get_input_list(), first, next, node) {
		vb_value_box_t *value = node->value;
		value->value = is_first ? 0 : 5;
		is_first = false;
	}
	assert(wc_reset_condition());
	assert(wc_get_expected_output_size() == 0);
}

static void test_empty_expected_output_requires_stop_read(void)
{
	initialize_level(LV_LEVEL_13);
	tr_set_tutorials_enabled(false);
	force_stop_first_inputs();
	frame(LV_LEVEL_13);
	press(LV_LEVEL_13, PLAY);
	for (int frame_index = 0; frame_index < 8; frame_index++) {
		frame(LV_LEVEL_13);
	}
	assert(mc_get_operation_flag() == NO_OPERATION && unlock_count == 0);

	press(LV_LEVEL_13, STOP);
	force_stop_first_inputs();
	add_line("MOV rax [ib]");
	frame(LV_LEVEL_13);
	press(LV_LEVEL_13, PLAY);
	advance_until_result(LV_LEVEL_13);
	/*
	 * Validation starts only after the visible run completes, so this flag
	 * shows the stop read completed it; generated inputs then reject a
	 * program that ignores values after the first read.
	 */
	assert(mc_get_operation_flag() == VALIDATION_FAILED);
	assert(unlock_count == 0);
	assert(bf_get_output_list()->count == 0);
	destroy_level_fixture(LV_LEVEL_13);
}

/*
 * Runs lines in the visible engine and, on the same level input and
 * condition, in the headless driver, then compares semantic outcomes.
 */
static void assert_headless_matches_visible(int level,
	const char *const *lines, size_t line_count, int flag,
	hx_result_t expected_result)
{
	initialize_level(level);
	tr_set_tutorials_enabled(false);
	for (size_t index = 0; index < line_count; index++) {
		add_line(lines[index]);
	}
	cw_update_saved_jump_instructions();

	int input[EC_VALUE_CAPACITY];
	int input_count = 0;
	LIST_FOREACH(get_input_list(), first, next, node) {
		assert(input_count < EC_VALUE_CAPACITY);
		input[input_count++] = ((vb_value_box_t *)node->value)->value;
	}
	wc_config_t config;
	hx_goal_t goal;
	ec_context_t context;
	assert(wc_get_condition(&config));
	assert(hx_goal_init(&goal, &config, input, input_count,
	                    lv_get_level_instructions_limit()) == WC_RESULT_OK);
	assert(ec_init(&context, cw_get_code_program(), input, input_count,
	               EXECUTION_FRAME_LIMIT) == EC_OK);
	hx_result_t result;
	while ((result = hx_step(&context, &goal)) == HX_EXECUTED) {
	}

	/* Runs before the visible engine, which must be unaffected by it. */
	vd_request_t request = {
		.program = cw_get_code_program(),
		.input = bf_get_input_properties(),
		.condition = config,
		.code_limit = lv_get_level_instructions_limit(),
		.case_count = VD_DEFAULT_CASE_COUNT,
		.seed = (uint32_t)level
	};
	vd_session_t session;
	vd_status_t validation = vd_begin(&session, &request);
	while (validation == VD_RUNNING) {
		validation = vd_advance(&session, 1000);
	}
	assert(validation == (expected_result == HX_COMPLETED ?
	                      VD_PASSED : VD_COUNTEREXAMPLE));

	frame(level);
	press(level, FAST);
	advance_until_result(level);
	assert(mc_get_operation_flag() == flag && result == expected_result);
	int output_index = 0;
	{
		LIST_FOREACH(bf_get_output_list(), first, next, node) {
			assert(output_index < context.output_count);
			assert(((vb_value_box_t *)node->value)->value ==
			       context.output[output_index++]);
		}
	}
	assert(output_index == context.output_count);
	assert(input_count - get_input_buffer_list_size() ==
	       context.input_position);
	{
		LIST_FOREACH(rg_get_register_list(), first, next, node) {
			reg_t *reg = node->value;
			assert(reg->value.value == *ec_register_slot(&context, reg->id));
		}
	}
	assert(rg_get_flag_value_box_by_id(ZF).value == context.zero_flag);
	ec_clear(&context);
	destroy_level_fixture(level);
}

/* Reaches VALIDATION_FAILED on level 13 with a program ignoring later reads. */
static void fail_validation_on_level_13(void)
{
	force_stop_first_inputs();
	frame(LV_LEVEL_13);
	press(LV_LEVEL_13, PLAY);
	advance_until_result(LV_LEVEL_13);
	assert(mc_get_operation_flag() == VALIDATION_FAILED);
	assert(unlock_count == 0);
}

static void inspect_and_assert_replay_state(code_line_t *line)
{
	next_result = RUN_RESULT_ACTION_INSPECT;
	frame(LV_LEVEL_13);
	assert(mc_get_operation_flag() == NO_OPERATION && !mc_get_run_ended());
	assert(cp_count(cw_get_code_program()) == 1 &&
	       cp_get(cw_get_code_program(), 0) == line);
	assert(line->state != EXECUTED);
	assert(bf_get_output_list()->count == 0);
	int index = 0;
	{
		LIST_FOREACH(get_input_list(), first, next, node) {
			assert(index < last_counterexample.input_count);
			assert(((vb_value_box_t *)node->value)->value ==
			       last_counterexample.input[index++]);
		}
	}
	assert(index == last_counterexample.input_count);
	{
		LIST_FOREACH(rg_get_register_list(), first, next, node) {
			assert(((reg_t *)node->value)->value.value == NO_VALUE);
		}
	}
	int expected[EC_VALUE_CAPACITY];
	int expected_count = 0;
	wc_config_t config;
	assert(wc_get_condition(&config));
	assert(wc_build_expected_values(&config, last_counterexample.input,
	                                last_counterexample.input_count,
	                                expected, EC_VALUE_CAPACITY,
	                                &expected_count) == WC_RESULT_OK);
	assert(wc_get_expected_output_size() == expected_count);
}

static void test_inspect_replays_counterexample(void)
{
	initialize_level(LV_LEVEL_13);
	tr_set_tutorials_enabled(false);
	add_line("MOV rax [ib]");
	code_line_t *line = cp_get(cw_get_code_program(), 0);
	fail_validation_on_level_13();
	assert(last_counterexample.input_count > 0);

	/* The replay uses the visible engine and neither validates nor unlocks. */
	inspect_and_assert_replay_state(line);
	int executions = execution_call_count;
	int advances = validation_advance_count;
	press(LV_LEVEL_13, PLAY);
	advance_until_result(LV_LEVEL_13);
	int flag = mc_get_operation_flag();
	assert(flag != MC_WIN && flag != VALIDATION_FAILED &&
	       flag != VALIDATION_UNAVAILABLE);
	assert(execution_call_count > executions);
	assert(validation_advance_count == advances);
	assert(unlock_count == 0);

	/* Back restores generated input and the usual validation workflow. */
	return_from_result(LV_LEVEL_13);
	fail_validation_on_level_13();
	assert(validation_advance_count > advances);

	/* A visible success on a replay is withheld rather than validated. */
	inspect_and_assert_replay_state(line);
	force_stop_first_inputs();
	advances = validation_advance_count;
	press(LV_LEVEL_13, PLAY);
	advance_until_result(LV_LEVEL_13);
	assert(mc_get_operation_flag() == VALIDATION_UNAVAILABLE);
	assert(validation_advance_count == advances);
	assert(unlock_count == 0);
	destroy_level_fixture(LV_LEVEL_13);
}

static void test_headless_matches_visible_execution(void)
{
	static const char *const loop_copy[] = {
		"line 0", "MOV rax [ib]", "MOV [ob] rax", "JMP 0"
	};
	static const char *const group_sums[] = {
		"MOV rbx IMMUP0", "line 1", "MOV rax [ib]", "ADD rax [ib]",
		"MOV [ob] rax", "MOV [ob] rbx", "JMP 1"
	};
	static const char *const decreasing_offset[] = {
		"MOV rax IMMUP10", "line 1", "MOV rbx [ib]", "ADD rbx rax",
		"MOV [ob] rbx", "ADD rax IMMUP_1", "JMP 1"
	};
	static const char *const stop_at_zero[] = {
		"line 0", "MOV rax [ib]", "CMP rax IMMUP0", "JE 6",
		"MOV [ob] rax", "JMP 0", "line 6"
	};
	static const char *const filter_until_zero[] = {
		"line 0", "MOV rax [ib]", "CMP rax IMMUP0", "JE 8",
		"CMP rax IMMUP7", "JNE 0", "MOV [ob] rax", "JMP 0", "line 8"
	};
	static const char *const wrong_output[] = {
		"line 0", "MOV rax [ib]", "ADD rax IMMUP1", "MOV [ob] rax"
	};
	static const char *const too_long[] = {
		"line 0", "MOV rax [ib]", "MOV [ob] rax", "MOV rbx rax", "JMP 0"
	};
	static const char *const single_read[] = {"MOV rax [ib]"};
#define LINES(lines) lines, sizeof(lines) / sizeof(lines[0])
	assert_headless_matches_visible(LV_LEVEL_8, LINES(loop_copy), MC_WIN,
	                                HX_COMPLETED);
	assert_headless_matches_visible(LV_LEVEL_11, LINES(group_sums), MC_WIN,
	                                HX_COMPLETED);
	assert_headless_matches_visible(LV_LEVEL_12, LINES(decreasing_offset),
	                                MC_WIN, HX_COMPLETED);
	assert_headless_matches_visible(LV_LEVEL_13, LINES(stop_at_zero), MC_WIN,
	                                HX_COMPLETED);
	assert_headless_matches_visible(LV_LEVEL_14, LINES(filter_until_zero),
	                                MC_WIN, HX_COMPLETED);
	assert_headless_matches_visible(LV_LEVEL_8, LINES(wrong_output),
	                                INVALID_OUTPUT_VALUE, HX_INVALID_OUTPUT);
	assert_headless_matches_visible(LV_LEVEL_8, LINES(too_long),
	                                EXCEEDS_CODE_LIMIT, HX_EXCEEDS_CODE_LIMIT);
	assert_headless_matches_visible(LV_LEVEL_11, LINES(single_read),
	                                OUTPUT_BUFFER_INCOMPLETE,
	                                HX_OUTPUT_INCOMPLETE);
#undef LINES
}

static const char *const validated_loop_copy[] = {
	"line 0", "MOV rax [ib]", "MOV [ob] rax", "JMP 0"
};

static void start_validated_loop_copy(void)
{
	initialize_level(LV_LEVEL_8);
	tr_set_tutorials_enabled(false);
	for (size_t index = 0; index < sizeof(validated_loop_copy) /
	     sizeof(validated_loop_copy[0]); index++) {
		add_line(validated_loop_copy[index]);
	}
	cw_update_saved_jump_instructions();
	frame(LV_LEVEL_8);
	press(LV_LEVEL_8, FAST);
}

static void advance_until_validating(void)
{
	for (int frame_index = 0;
	     frame_index < EXECUTION_FRAME_LIMIT && !mc_get_run_ended() &&
	         mc_get_operation_flag() == NO_OPERATION;
	     frame_index++) {
		frame(LV_LEVEL_8);
	}
	assert(mc_get_run_ended() &&
	       mc_get_operation_flag() == NO_OPERATION && unlock_count == 0);
}

static void test_validation_gates_level_completion(void)
{
	start_validated_loop_copy();
	advance_until_validating();
	int output_count = bf_get_output_list()->count;
	int executions = execution_call_count;
	press(LV_LEVEL_8, PLAY);
	frame(LV_LEVEL_8);
	assert(execution_call_count == executions);
	assert(mc_get_operation_flag() == NO_OPERATION && unlock_count == 0);

	advance_until_result(LV_LEVEL_8);
	assert(mc_get_operation_flag() == MC_WIN && unlock_count == 1);
	assert(execution_call_count == executions);
	assert(bf_get_output_list()->count == output_count);
	for (int frame_index = 0; frame_index < 8; frame_index++) {
		frame(LV_LEVEL_8);
	}
	assert(mc_get_operation_flag() == MC_WIN && unlock_count == 1);
	destroy_level_fixture(LV_LEVEL_8);
}

static void test_reset_cancels_validation(void)
{
	start_validated_loop_copy();
	advance_until_validating();
	press(LV_LEVEL_8, STOP);
	assert(!mc_get_run_ended());
	/* Far more frames than the cancelled validation would have needed. */
	for (int frame_index = 0; frame_index < 512; frame_index++) {
		frame(LV_LEVEL_8);
	}
	assert(mc_get_operation_flag() == NO_OPERATION && unlock_count == 0);

	press(LV_LEVEL_8, FAST);
	advance_until_result(LV_LEVEL_8);
	assert(mc_get_operation_flag() == MC_WIN && unlock_count == 1);
	destroy_level_fixture(LV_LEVEL_8);
}

static void test_unavailable_validation_withholds_completion(void)
{
	start_validated_loop_copy();
	input_properties_t properties = bf_get_input_properties();
	input_properties_t unsupported = properties;
	unsupported.type = CHAR;
	/* Visible input is already generated; only validation sees this. */
	bf_set_input_properties(unsupported);
	advance_until_result(LV_LEVEL_8);
	assert(mc_get_operation_flag() == VALIDATION_UNAVAILABLE);
	assert(unlock_count == 0);
	assert(cp_count(cw_get_code_program()) ==
	       (int)(sizeof(validated_loop_copy) / sizeof(validated_loop_copy[0])));
	bf_set_input_properties(properties);
	destroy_level_fixture(LV_LEVEL_8);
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
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(im_init_imm_assets());
	texture_t *icon = dw_create_text_tex(">", C_WHITE);
	assert(icon != NULL);
	stop_button = fast_button = play_button = step_forward_button = icon;
	g_lv_arrow = g_ib_arrow = g_ob_arrow = g_exec_arrow = icon;
	g_reg_arrow = g_imm_up_arrow = icon;
	sb_init_stage_btns();
	bf_set_input_box(bf_get_input_buffer_bounds());
	bf_set_output_box(bf_get_output_buffer_bounds());
	bf_init_buffer_assets();
	bf_init_buf_ops();
	cw_init_code_window_texture();
	srand(7);

	test_level_zero_execution(PLAY);
	test_level_zero_execution(STEP);
	test_level_zero_execution(FAST);
	test_introductory_configuration();
	test_optional_controls_configuration_validation();
	test_empty_and_pending_programs();
	test_empty_programs_on_other_levels();
	test_other_intro_execution_modes();
	test_execution_mode_transitions();
	test_step_operation_error_and_retry();
	test_restart_clears_program();
	test_backward_jump_is_not_completed();
	test_empty_expected_output_requires_stop_read();
	test_headless_matches_visible_execution();
	test_validation_gates_level_completion();
	test_reset_cancels_validation();
	test_unavailable_validation_withholds_completion();
	test_inspect_replays_counterexample();

	cw_destroy_renderer_assets();
	cl_destroy_operand(input_buffer);
	cl_destroy_operand(output_buffer);
	input_buffer = output_buffer = NULL;
	dw_free_texture(input_text);
	dw_free_texture(output_text);
	input_text = output_text = NULL;
	free(stop);
	free(step);
	free(play);
	free(fast);
	g_lv_arrow = g_ib_arrow = g_ob_arrow = g_exec_arrow = NULL;
	g_reg_arrow = g_imm_up_arrow = NULL;
	dw_free_texture(icon);
	im_destroy_imm_assets();
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("tutorial execution tests passed");
	return 0;
}
