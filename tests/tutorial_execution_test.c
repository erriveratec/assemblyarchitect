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
#define fl_save_level(player, level) ((void)(player), (void)(level))
#include "../source/stages.c"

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

static void deactivate_level_zero_introduction(void)
{
	tr_deactivate("welcome");
	tr_deactivate("review_challenge");
	tr_deactivate("objective");
	tr_deactivate("review_first_mov");
}

static void assert_matching_step(const char *name)
{
	cs_context_t context = cs_capture_context();
	const tutorial_step_t *step = tr_get_matching_step(&context);
	assert(step != NULL && strcmp(step->name, name) == 0);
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

static void test_level_zero_tutorial(int button)
{
	initialize_level(LV_LEVEL_0);
	deactivate_level_zero_introduction();
	add_line("MOV rax [ib]");
	frame(LV_LEVEL_0);
	assert_matching_step("run_first_instruction");
	press(LV_LEVEL_0, button);
	advance_until_line_executed(LV_LEVEL_0, 0);
	if (button != STEP) advance_until_result(LV_LEVEL_0);
	assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);
	frame(LV_LEVEL_0);
	assert(!tr_is_active("run_first_instruction"));
	assert_matching_step("explain_missing_output");

	return_from_result(LV_LEVEL_0);
	assert_matching_step("select_second_mov");
	add_line("MOV [ob] rax");
	frame(LV_LEVEL_0);
	assert_matching_step("review_program");
	press(LV_LEVEL_0, button);
	assert(!tr_is_active("review_program"));
	assert(mc_get_operation_flag() == NO_OPERATION);
	frame(LV_LEVEL_0);
	assert_matching_step("run_program");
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
	assert(tr_get_named_step("completion") == NULL);
	cs_context_t context = cs_capture_context();
	assert(tr_get_matching_step(&context) == NULL);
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
		assert(tr_is_active("welcome"));
		press(level, FAST);
		assert(tr_is_active("welcome"));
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
	assert_matching_step("welcome");
	assert(sb_get_sb_rect(STEP).y == sb_get_stage_btns().y);
	assert(sb_get_sb_rect(FAST).y == sb_get_stage_btns().y);
	press(LV_LEVEL_1, FAST);
	assert(!tr_is_active("welcome"));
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
	frame(LV_LEVEL_0);
	assert_matching_step("welcome");
	press(LV_LEVEL_0, STEP);
	assert(!tr_is_active("welcome"));
	assert(tr_is_active("run_first_instruction"));
	assert(mc_get_operation_flag() == NO_OPERATION);
	frame(LV_LEVEL_0);
	assert_matching_step("review_challenge");
	press(LV_LEVEL_0, FAST);
	assert(!tr_is_active("review_challenge"));
	assert(tr_is_active("run_first_instruction"));
	assert(mc_get_operation_flag() == NO_OPERATION);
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
		assert(tr_is_active("run_first_instruction"));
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
			assert(tr_is_active("run_first_instruction"));
		}
		cw_clear_code_list();
	}
	destroy_level_fixture(LV_LEVEL_0);
}

static void test_other_intro_tutorial_modes(void)
{
	const int buttons[] = {PLAY, FAST, STEP};
	for (int level = LV_LEVEL_1; level <= LV_LEVEL_3; level++) {
		for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
		     index++) {
			initialize_level(level);
			tr_deactivate("welcome");
			tr_deactivate("review_challenge");
			tr_deactivate("plan");
			tr_deactivate("complete_execution");
			int line_count = level == LV_LEVEL_1 ? 2 :
			                 level == LV_LEVEL_2 ? 4 : 6;
			for (int line_index = 0; line_index < line_count; line_index++) {
				bool load_input = line_index == 0 ||
				                  (level == LV_LEVEL_3 && line_index % 2 == 0);
				add_line(load_input ? "MOV rax [ib]" : "MOV [ob] rax");
			}
			frame(level);
			if (level != LV_LEVEL_3) assert_matching_step("run_program");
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
			if (level != LV_LEVEL_3) assert_matching_step("completion");
			assert(unlock_count == 1);
			destroy_level_fixture(level);
		}
	}
}

static void test_other_intro_empty_programs(void)
{
	const int buttons[] = {STEP, FAST};
	for (int level = LV_LEVEL_1; level <= LV_LEVEL_3; level++) {
		initialize_level(level);
		tr_deactivate("welcome");
		tr_deactivate("review_challenge");
		tr_deactivate("plan");
		tr_deactivate("complete_execution");
		frame(level);
		int step_count = tr_get_step_count();
		bool *active = calloc((size_t)step_count, sizeof(*active));
		assert(active != NULL);
		for (int index = 0; index < step_count; index++) {
			active[index] = tr_get_step(index)->active;
		}
		for (size_t index = 0; index < sizeof(buttons) / sizeof(buttons[0]);
		     index++) {
			press(level, buttons[index]);
			assert(mc_get_operation_flag() == OUTPUT_BUFFER_INCOMPLETE);
			frame(level);
			assert(cp_count(cw_get_code_program()) == 0);
			for (int step_index = 0; step_index < step_count; step_index++) {
				assert(tr_get_step(step_index)->active == active[step_index]);
			}
			return_from_result(level);
		}
		free(active);
		destroy_level_fixture(level);
	}
}

static void test_execution_mode_transitions(void)
{
	initialize_level(LV_LEVEL_0);
	deactivate_level_zero_introduction();
	tr_deactivate("review_program");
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
	deactivate_level_zero_introduction();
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

static void test_restart_restores_introductory_guidance(void)
{
	initialize_level(LV_LEVEL_0);
	deactivate_level_zero_introduction();
	add_line("MOV rax [ib]");
	frame(LV_LEVEL_0);
	press(LV_LEVEL_0, STEP);
	advance_until_result(LV_LEVEL_0);
	frame(LV_LEVEL_0);
	return_from_result(LV_LEVEL_0);
	assert(!tr_is_active("run_first_instruction"));

	reset_requested = true;
	frame(LV_LEVEL_0);
	assert(cp_count(cw_get_code_program()) == 0);
	assert(tr_is_active("welcome"));
	assert(tr_is_active("run_first_instruction"));
	assert(sb_are_step_btns_avail());
	assert(sb_get_sb_rect(STEP).y == sb_get_stage_btns().y);
	press(LV_LEVEL_0, STEP);
	assert(!tr_is_active("welcome"));
	assert(mc_get_operation_flag() == NO_OPERATION);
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

	test_level_zero_tutorial(PLAY);
	test_level_zero_tutorial(STEP);
	test_level_zero_tutorial(FAST);
	test_introductory_configuration();
	test_optional_controls_configuration_validation();
	test_empty_and_pending_programs();
	test_other_intro_empty_programs();
	test_other_intro_tutorial_modes();
	test_execution_mode_transitions();
	test_step_operation_error_and_retry();
	test_restart_restores_introductory_guidance();
	test_backward_jump_is_not_completed();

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
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("tutorial execution tests passed");
	return 0;
}
