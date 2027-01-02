#include <assert.h>
#include <stdbool.h>
#include "game_mechanics_mc.h"
#include "ui/run_result_rr.h"
#include "tutorial_tr.h"
#include "aux.h"
#include "ui/button_bt.h"
#include "ui/reset_menu_rm.h"
#include "ui/escape_menu_em.h"
#include "ui/instruction_feedback_if.h"
#include "ui/tutorial_review_trv.h"
#include "stages.h"
#include "code_window_cw.h"
#include "code_program_cp.h"
#include "code_interaction_ci.h"
#include "code_edit_ce.h"
#include "instruction_window_iw.h"
#include "instruction_layout_il.h"
#include "buffers_bf.h"
#include "registers_rg.h"
#include "file_fl.h"
#include "dimensions_dm.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "levels_lv.h"
#include "mouse_ms.h"
#include "arrow_ar.h"
#include "immediates_im.h"
#include "electron_fx.h"
#include "text_tx.h"
#include "gameplay/win_condition_wc.h"
#include "gameplay/validation_vd.h"
#include "gameplay/operand_highlights_oh.h"
#include "gameplay/highlight_animation_ha.h"

/* Headless instructions executed per frame while validation runs. */
#ifndef STAGE_VALIDATION_STEPS_PER_FRAME
#define STAGE_VALIDATION_STEPS_PER_FRAME 2048
#endif

typedef enum stage_validation_t {
	STAGE_VALIDATION_INACTIVE,
	STAGE_VALIDATION_VALIDATING,
	STAGE_VALIDATION_PASSED,
	STAGE_VALIDATION_FAILED,
	STAGE_VALIDATION_UNAVAILABLE
} stage_validation_t;

typedef struct level_flags_t {
	bool play;
	bool stop;
	bool stop_enabled;
	bool fast;
	bool step;
	bool step_fst;
	bool non_stop;
	/* Borrows the code program; reset whenever the flags are reset. */
	stage_validation_t validation;
	vd_session_t validation_session;
	/* The input buffer holds a replayed counterexample; no edit since. */
	bool inspecting;
} level_flags_t;

int g_player = FL_NO_PLAYER;
static trv_controller_t *g_tutorial_review;

void                stage_drawings(int level, int operation_id);
static code_line_t *pending_operand_handler(void);
static void         flag_handler(level_flags_t *flags, int clicked_button);
static code_line_t *edit_code(int level_id, level_flags_t *flags);
static void         reset_level(level_flags_t *flags);
static void         destroy_level(level_flags_t *flags);
static void         init_stage_assets(void);
static void         code_updated_actions(int level_id,
                                         level_flags_t *flags);
static void         rst_btn_hdl(int level_id, level_flags_t *f);
static int          get_sector_id(int level_id);

/* Function: reset_level_flags
 * -------------------------------------
 * Arguments:
 * 	flags: the flag levels that will be reset
 *
 * Return:
 *	void.
 */
void reset_level_flags(level_flags_t *flags)
{
	flags->play         = false;
	flags->stop         = false;
	flags->stop_enabled = false;
	flags->fast         = false;
	flags->step         = false;
	flags->step_fst     = false;
	flags->non_stop     = false;
	flags->validation   = STAGE_VALIDATION_INACTIVE;
	flags->inspecting   = false;
}

/* Function: init_stage_assets
 * ----------------------------------------------------------------------------
 * Initializes several aspects of the stages that were initialized
 * as the level was created. Independly of the level that player is playing.
 * the stages should be initialized. Code box and instruction box should not
 * be initialized here.
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	void.
 */
static void init_stage_assets(void)
{
	sb_init_stage_btns();

	SDL_Rect r0 = bf_get_input_buffer_bounds();
	bf_set_input_box(r0);

	SDL_Rect r1 = bf_get_output_buffer_bounds();
	bf_set_output_box(r1);

	SDL_Rect ib = bf_get_input_label_anchor();
	SDL_Rect r2 = {.x = r0.x, .y = ib.y, .w = r0.w, .h = ib.h + r0.h};
	bf_set_input_buffer_button(r2);

	SDL_Rect ob = bf_get_output_label_anchor();
	SDL_Rect r3 = {.x = r1.x, .y = r1.y, .w = r1.w, .h = ob.h + r1.h};
	bf_set_output_buffer_button(r3);

	bf_init_buf_ops();
}

/* Function: init_level
 * -------------------------------------
 * Arguments:
 * stage_id: the id for the specific stage that is going to be played
 *
 * Return:
 *	true: used for the caller of the function.
 */
void init_level(int level_id)
{
	assert(level_id >= 0 && level_id < LV_LEVEL_MAX && "Invalid stage id");

	if (g_tutorial_review == NULL) {
		g_tutorial_review = trv_create();
	}
	init_stage_assets();
	bf_create_input_list();
	bf_create_output_list();
	bf_reset_win_condition();

	if (!tr_load_level(level_id)) {
		fprintf(stderr, "Unable to load tutorial for level %d\n", level_id);
	}

	wc_create_expected_output();
	lv_init_level_assets(level_id);

	// goes before the load level
	SDL_Rect code_box = cw_get_stage_code_box();
	SDL_Rect register_size = rg_get_panel_size();
	SDL_Rect register_bounds = {
		.x = code_box.x + code_box.w,
		.y = register_size.y,
		.w = register_size.w,
		.h = register_size.h
	};
	rg_set_register_box(register_bounds);

	fl_file_initialize_level(level_id);
	if (!cw_set_challenge_level(level_id)) {
		fprintf(stderr, "Unable to initialize challenge text for level %d\n",
		        level_id);
	}

	// must go after level loading
	rg_init_flag_and_vboxes();

	SDL_Rect r1 = cw_get_stage_code_box();
	cw_set_scroll_box(r1);
	cw_set_code_box(r1);

	cw_create_code_list();
	fl_load_save_file(g_player, level_id);
	mc_init_avatar();

	ar_initialize_arrows();
	return;
}

/* Function: destroy_level
 * -----------------------------------------------------------------------------
 * This function should be called each time the player leaves a level as it
 * should clean everything for the next invocation of the level.
 *
 * Arguments:
 * stage_id: the id for the specific stage that is going to be played
 *
 * Return:
 *	void
 */
static void destroy_level(level_flags_t *flags)
{
	trv_clear(g_tutorial_review);
	sb_set_modal_input_blocked(false);
	oh_clear();
	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	cw_destroy_code_window_assets();
	iw_destroy_instruction_list();
	tr_clear();
	rg_destroy_register_list();
	rg_destroy_value_boxes();
	reset_level_flags(flags);
	bf_reset_input_list_x_pos();
	mc_destroy_avatar_textures();
	return;
}

/* Function: stages_drawings
 * -----------------------------------------------------------------------------
 * Does all the drawings regarding a level
 *
 * Arguments:
 *	level: id of the level that is being rendered
 *
 * Return:
 *	Void.
 */
void stage_drawings(int level, int operation_id)
{
	ha_begin_frame();
	iw_draw_ins_box();
	cw_draw_code_window();
	float animation_limit = cw_get_challenge_highlight_limit();
	sb_draw_stage_btns(cp_count(cw_get_code_program()), animation_limit);
	im_draw_imm(animation_limit);
	ar_display_arrow(AR_EXEC, animation_limit);
	bf_draw_buffers(animation_limit);
	rg_draw_registers(animation_limit);
	mc_draw_avatar();
	sb_draw_ret_btn();
	sb_draw_rst_btn();
	sb_draw_tutorial_review_btn();
	lv_level_drawings(level);
	ifb_draw();
	/*
	 * Results are the final gameplay layer, above contextual and tutorial UI.
	 * Application reset/escape menus retain priority in stage_level().
	 */
	rr_render(operation_id);
	trv_draw(g_tutorial_review);
	/* Modal blockers suppress labels while those interfaces own the frame. */
	sb_draw_hover_labels();
}

bool stages_handle_tutorial_review_escape(void)
{
	return trv_handle_escape(g_tutorial_review);
}

void stages_destroy_tutorial_review(void)
{
	trv_destroy(&g_tutorial_review);
}

/* Function: stage_button_handler
 * ----------------------------------------------------------------------------
 * Arguments:
 * 	None.
 *
 * Return:
 *	void.
 */
void stage_button_handler(void)
{
	int clicked_button = identify_clicked_stage_button();

	switch (clicked_button) {
	case STOP:

		break;

	case STEP:

		break;

	case PLAY:

		break;

	case FAST:

		break;

	case INVALID:

		break;
	}
}

/* Function: flag_handler
 * ----------------------------------------------------------------------------
 * Sets the value of flags of the state of the game
 *
 * Arguments:
 * 	flags: level flags.
 *	clicked_button: ide of the stage button clicked by the player
 *
 * Return:
 *	void.
 */
static void flag_handler(level_flags_t *flags, int clicked_button)
{
	assert(clicked_button != INVALID && "Invalid clicked button");
	assert(flags != NULL && "The flags pointer is NULL");

	switch (clicked_button) {
	case PLAY:
		if (flags->play == false && flags->step_fst == false &&
		    cp_count(cw_get_code_program()) > 0) {
			ar_reset_execution_arrow();
		}
		flags->play         = true;
		flags->non_stop     = true;
		flags->stop         = false;
		flags->stop_enabled = true;
		flags->fast         = false;
		flags->step         = false;
		flags->step_fst     = true;
		ax_set_fast_move_delta(false);
		ax_set_arrow_mdelta(false);
		break;
	case STOP:
		flags->stop     = true;
		flags->non_stop = false;
		flags->play     = false;
		flags->fast     = false;
		flags->step     = false;
		flags->step_fst = false;
		mc_reset_invalid_operation_flag();
		ax_set_fast_move_delta(false);
		ax_set_arrow_mdelta(false);
		break;
	case FAST:
		if (flags->play == false && flags->step_fst == false &&
		    cp_count(cw_get_code_program()) > 0) {
			ar_reset_execution_arrow();
		}
		flags->fast         = true;
		flags->play         = true;
		flags->stop         = false;
		flags->non_stop     = true;
		flags->stop_enabled = true;
		flags->step         = false;
		flags->step_fst     = true;
		ax_set_fast_move_delta(true);
		ax_set_arrow_mdelta(true);
		break;
	case STEP:
		if (flags->step_fst == false &&
		    cp_count(cw_get_code_program()) > 0) {
			ar_reset_execution_arrow();
		}
		flags->step_fst     = true;
		flags->step         = true;
		flags->stop         = false;
		flags->non_stop     = true;
		flags->stop_enabled = true;
		flags->play         = false;
		flags->fast         = false;
		ax_set_fast_move_delta(false);
		ax_set_arrow_mdelta(false);
		break;
	}
}
/* Function: code_updated_actions
 * ----------------------------------------------------------------------------
 * Performs all the actions that need to be done in the game logic when
 * the code has been updated with a new line or deleted line
 * Saves the state of the game.
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
static void code_updated_actions(int level_id, level_flags_t *flags)
{
	/* An edited program is no longer the one that produced the replay. */
	flags->inspecting = false;
	fl_save_level(g_player, level_id);
	lv_upd_level_assets(level_id);
}

/* Function: pending_operand_handler
 * ----------------------------------------------------------------------------
 * This function is called when an instruction is pending an operand.
 * In case that the instruction that is pending an operand is a jump, it
 * generates the label operand to be put on the code
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	NULL, if the peding operand is not a line, LABEL if the operand is a line.
 */
static code_line_t *pending_operand_handler(void)
{
	bool reg_sel   = rg_chk_rel_in_reg();
	bool buf_sel   = bf_ms_rel_in_buf();
	bool imm_sel   = im_ms_rel_in_upimm();
	bool rel       = ms_left_released();

	code_line_t *l = cw_get_code_line_pending_operand();
	code_line_t *r = NULL;
	if (l == NULL || l->ins == NULL) {
		return NULL;
	}
	cw_highlight_code_pending_operand();

	if (cl_is_ins_jmp_type(l->ins->id) == true && l->state == MISSING_OP1) {
		r = cw_create_automatic_jump_label(l);
	} else if (reg_sel == true && lv_is_reg_selectable() == true) {
		operand_t *r = rg_create_sel_reg_op();
		ce_diagnostic_t diagnostic = {0};
		if (cw_assign_op_to_line_with_diagnostic(r, l, &diagnostic) ==
		    CE_INCOMPATIBLE_OPERAND) {
			(void)ifb_open(&diagnostic);
		}
	} else if (buf_sel == true && lv_is_buf_selectable() == true) {
		operand_t *b = bf_create_sel_buf_op();
		ce_diagnostic_t diagnostic = {0};
		if (cw_assign_op_to_line_with_diagnostic(b, l, &diagnostic) ==
		    CE_INCOMPATIBLE_OPERAND) {
			(void)ifb_open(&diagnostic);
		}
	} else if (imm_sel == true) {
		operand_t *i = im_create_sel_imm_op();
		ce_diagnostic_t diagnostic = {0};
		if (cw_assign_op_to_line_with_diagnostic(i, l, &diagnostic) ==
		    CE_INCOMPATIBLE_OPERAND) {
			(void)ifb_open(&diagnostic);
		}
	} else if (rel == true && reg_sel == false && buf_sel == false &&
	           imm_sel == false) {
		if (l->state == CHANGING_OP1 || l->state == CHANGING_OP2) {
			cw_cancel_pending_operand_change();
		}
	}
	return r;
}

/* Function: edit_code
 * ----------------------------------------------------------------------------
 * This function is called when the player is able to edit or alter the code
 * that is present in the code window.
 *
 * Arguments:
 * 	level_id: Required for the save file when the code is saved.
 *
 * Return:
 *	true if the player is holding a line, false if otherwise
 */
static code_line_t *edit_code(int level_id, level_flags_t *flags)
{
	assert(level_id >= 0 && level_id <= LV_LEVEL_QUANTITY &&
	       "Incorrect level_id value");

	static code_line_t *line          = NULL;
	bool                left_pressed  = ms_left_pressed();
	bool                left_released = ms_left_released();
	static bool         hold_line     = false;

	if (ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY) && line == NULL &&
	    cw_check_code_sorted() == true && cw_chk_click_code() == false &&
	    cw_chk_click_code_op() == false) {
		line = pending_operand_handler();
		if (!ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
			code_updated_actions(level_id, flags);
		}
		if (line != NULL) {
			hold_line = true;
		}
	} else {
		ci_hit_results_t hits = {
			.left_pressed = left_pressed || hold_line,
			.has_held_line = line != NULL
		};
		hits.operand = cw_chk_click_code_op() && line == NULL &&
			lv_is_code_editable();
		hits.instruction = !hits.operand && iw_chk_click_ins() &&
			line == NULL && lv_is_code_editable();
		hits.code_line = !hits.operand && !hits.instruction &&
			cw_chk_click_code() && line == NULL && lv_is_code_editable();
		hits.right_clicked_code_line = !hits.operand && !hits.instruction &&
			!hits.code_line && cw_chk_rclick_code() && line == NULL;
		switch (ci_translate_hits(&hits)) {
		case CI_ACTION_SELECT_OPERAND:
			cw_change_clicked_code_line_state();
			break;
		case CI_ACTION_SELECT_INSTRUCTION:
			line = cl_new_code_line(iw_get_clicked_instruction());
			break;
		case CI_ACTION_SELECT_CODE_LINE:
			line = cw_get_clicked_code();
			break;
		case CI_ACTION_CLONE_CODE_LINE:
			if (cw_clone_rclicked_line(cw_get_rclicked_code(), &line) == CE_OK) {
				hold_line = true;
			} else {
				line = NULL;
				hold_line = false;
			}
			break;
		case CI_ACTION_UPDATE_HELD_LINE: {
			bool arrange = lv_is_arrange_enabled();
			bool delete = lv_is_del_enabled();
			cw_player_holding_instruction(line, arrange, delete);
			hold_line = !left_released;
			break;
		}
		case CI_ACTION_RELEASE_HELD_LINE:
			if (!cp_contains(cw_get_code_program(), line)) {
				cl_destroy_code_line(line);
			}
			if (!ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
				code_updated_actions(level_id, flags);
			}
			line = NULL;
			break;
		case CI_ACTION_NONE:
			break;
		}
	}
	return line;
}

/* Function: rst_btn_hdl
 * ----------------------------------------------------------------------------
 * Comprirses all the functions related to the rst button
 *
 * Arguments:
 *	flags: the flags of the level that will be reset.
 *
 * Return:
 *	void.
 */
static void rst_btn_hdl(int level_id, level_flags_t *flags)
{
	bool menu_was_active = rm_chk_rst_menu_state();

	bool reset_button_released = sb_chk_rel_rst_btn();

	if (reset_button_released) {
		rm_set_rst_menu(true);
	}

	bool reset_confirmed = rm_chk_rst_menu_btns(rm_chk_rst_menu_state());

	bool menu_is_active = rm_chk_rst_menu_state();

	bool menu_closed = menu_was_active && !menu_is_active;

	if (reset_confirmed) {
		reset_level(flags);

		cw_clear_code_list();
		lv_init_stage_code(level_id);
		code_updated_actions(level_id, flags);
		lv_init_level_assets(level_id);
		tr_load_level(level_id);
	}

	if (reset_button_released || menu_closed) {
		ms_reset_mouse_values();
	}
}

/* Function: reset_level
 * ----------------------------------------------------------------------------
 * Arguments:
 * 	level_id: the level number that is going to be reset.
 *	flags: the flags of the level that will be reset.
 *
 * Return:
 *	void.
 */
static void reset_level_to_input(level_flags_t *flags,
                                 const vd_counterexample_t *replay)
{
	trv_clear(g_tutorial_review);
	oh_clear();
	mc_reset_avatar();
	reset_level_flags(flags);
	rg_reset_register_values();
	if (replay == NULL ||
	    !bf_replace_input_list(replay->input, replay->input_count)) {
		bf_reset_input_list();
	}
	bf_reset_output_list();
	bf_reset_win_condition();
	wc_reset_expected_output();
	wc_reset_condition();
	cw_reset_code_execution();
	ar_hide_execution_arrow();
	mc_reset_invalid_operation_flag();
	mc_set_run_ended(false);
	ms_reset_mouse_values();
	rg_reset_ibox();
	rg_reset_obox();
	rg_reset_rflags();
	rr_reset_state();
}

static void reset_level(level_flags_t *flags)
{
	reset_level_to_input(flags, NULL);
}

/* Function: inspect_counterexample
 * ----------------------------------------------------------------------------
 * Resets execution with the input sequence that failed validation so the
 * unchanged program can be executed on it by the normal animated engine. The
 * counterexample is copied first because the reset ends its session.
 *
 * Return:
 *	false, after a normal reset, when no counterexample is held.
 */
static bool inspect_counterexample(level_flags_t *flags)
{
	if (flags->validation != STAGE_VALIDATION_FAILED ||
	    flags->validation_session.status != VD_COUNTEREXAMPLE) {
		reset_level(flags);
		return false;
	}
	vd_counterexample_t replay = flags->validation_session.counterexample;
	reset_level_to_input(flags, &replay);
	flags->inspecting = true;
	return true;
}

/* Function: get_sector_id
 * ----------------------------------------------------------------------------
 * Returns the sector selection state containing the level
 *
 * Arguments:
 * 	level_id: the level that the player is playing
 *
 * Return:
 *	The LV_SECTOR_* screen/state containing level_id.
 */
static int get_sector_id(int level_id)
{
	assert(level_id >= 0 && level_id < LV_LEVEL_MAX);

	if (level_id < LV_SECTOR_1_START) {
		return LV_SECTOR_0;
	}

	if (level_id < LV_SECTOR_2_START) {
		return LV_SECTOR_1;
	}

	if (level_id < LV_SECTOR_3_START) {
		return LV_SECTOR_2;
	}

	if (level_id < LV_SECTOR_4_START) {
		return LV_SECTOR_3;
	}

	return LV_SECTOR_4;
}

/* Function: begin_validation
 * ----------------------------------------------------------------------------
 * Starts background validation of the current program after a successful
 * visible run. The visible run is frozen so no further instruction executes
 * while validation is pending.
 */
static void begin_validation(int level_id, level_flags_t *flags, Uint64 ticks)
{
	vd_request_t request = {
		.program = cw_get_code_program(),
		.input = bf_get_input_properties(),
		.code_limit = lv_get_level_instructions_limit(),
		.case_count = VD_DEFAULT_CASE_COUNT,
		.seed = (uint32_t)ticks ^ ((uint32_t)level_id + 1u) * 2654435761u
	};
	flags->play       = false;
	flags->step       = false;
	flags->validation = STAGE_VALIDATION_VALIDATING;
	if (!wc_get_condition(&request.condition)) {
		flags->validation_session.status = VD_UNAVAILABLE;
		return;
	}
	(void)vd_begin(&flags->validation_session, &request);
}

/* Function: advance_validation
 * ----------------------------------------------------------------------------
 * Performs a bounded amount of validation work and applies its outcome.
 * Completion and level unlocking happen only after every case passes.
 */
static void advance_validation(int level_id, level_flags_t *flags)
{
	vd_session_t *session = &flags->validation_session;
	vd_status_t status = session->status;
	if (status == VD_RUNNING) {
		status = vd_advance(session, STAGE_VALIDATION_STEPS_PER_FRAME);
	}
	switch (status) {
	case VD_RUNNING:
		return;
	case VD_PASSED:
		flags->validation = STAGE_VALIDATION_PASSED;
		mc_set_operation_flag(MC_WIN);
		bf_set_win_condition();
		if (level_id + 1 < LV_LEVEL_MAX) {
			fl_enable_next_level(g_player, level_id + 1);
		}
		return;
	case VD_COUNTEREXAMPLE:
		/* An exhausted budget is inconclusive, not proof of a wrong result. */
		if (session->counterexample.reason != HX_BUDGET_EXHAUSTED) {
			flags->validation = STAGE_VALIDATION_FAILED;
			mc_set_operation_flag(VALIDATION_FAILED);
			return;
		}
		break;
	case VD_UNAVAILABLE:
		break;
	}
	flags->validation = STAGE_VALIDATION_UNAVAILABLE;
	mc_set_operation_flag(VALIDATION_UNAVAILABLE);
}

static int get_post_level_destination(int level_id, bool continued_after_win)
{
	if (continued_after_win &&
	    (level_id == LV_LEVEL_MAX - 1 ||
	     get_sector_id(level_id) != get_sector_id(level_id + 1))) {
		return LV_SELECT_SECTOR;
	}
	return get_sector_id(level_id);
}

int stage_level(int level_id)
{
	// Electron animation
	int                   W = dm_get_logical_width();
	int                   H = dm_get_logical_height();
	static fx_electron_t *fx;
	static Uint64         anim_prev_ms;
	Uint64                cur_time      = SDL_GetTicks64();
	static bool           electron_init = false;

	if (electron_init == false) {
		electron_init = true;
		fx            = fx_electron_create(g_renderer, W, H, NULL);
	}

	float dt     = (cur_time - anim_prev_ms) / 1000.0f;
	anim_prev_ms = cur_time;
	fx_electron_update(fx, dt);
	fx_electron_render(fx, g_renderer);

	// Electron animation

	int                  ret_val   = LV_PLAY_LEVEL;
	static code_line_t  *hold_line = NULL;
	static level_flags_t flags;
	int operation_id = mc_get_operation_flag();
	run_result_action_t result_action = RUN_RESULT_ACTION_NONE;
	bool review_frame_owned = trv_update(g_tutorial_review);
	bool review_visible = tr_are_tutorials_enabled() &&
	                      tr_get_reviewable_step_count() > 0;
	bool review_blocked = trv_is_active(g_tutorial_review) ||
	                      rm_chk_rst_menu_state() ||
	                      em_get_escape_state() ||
	                      rr_is_valid_operation(operation_id) ||
	                      ifb_is_active() ||
	                      hold_line != NULL;
	sb_set_tutorial_review_btn_state(review_visible, review_blocked);
	if (!review_frame_owned && sb_chk_rel_tutorial_btn()) {
		if (trv_open(g_tutorial_review)) {
			review_frame_owned = true;
		}
	}
	if (!review_frame_owned && !rm_chk_rst_menu_state()) {
		result_action = rr_update(operation_id);
		if (rr_is_valid_operation(operation_id)) {
			ms_consume_pointer_input(result_action != RUN_RESULT_ACTION_NONE);
		}
	}
	bool feedback_frame_owned = !review_frame_owned && ifb_update(
		!rm_chk_rst_menu_state() && !em_get_escape_state() &&
		!rr_is_valid_operation(operation_id) &&
		result_action == RUN_RESULT_ACTION_NONE);
	sb_set_modal_input_blocked(
		review_frame_owned || feedback_frame_owned ||
		rr_is_valid_operation(operation_id));
	bool back_to_level_selection = !review_frame_owned &&
	                               sb_chck_rel_ret_btn();

	if (!review_frame_owned) lv_set_hold_line(hold_line);

	if (!review_frame_owned && ms_left_pressed() &&
	    sb_chk_hov_rst_ret_btns()) {
    	ms_consume_left_press();
	}

	if (!review_frame_owned) rst_btn_hdl(level_id, &flags);
	bool continued_after_win =
	    operation_id == MC_WIN && result_action == RUN_RESULT_ACTION_CONTINUE;
	if (!review_frame_owned && result_action == RUN_RESULT_ACTION_BACK) {
		reset_level(&flags);
		flags.play = false;
	} else if (!review_frame_owned &&
	           result_action == RUN_RESULT_ACTION_INSPECT) {
		(void)inspect_counterexample(&flags);
	} else if (!review_frame_owned && continued_after_win) {
		rr_reset_state();
		back_to_level_selection = true;
	}
	operation_id = mc_get_operation_flag();
	lv_prepare_level_frame(level_id, operation_id);
	if (result_action != RUN_RESULT_ACTION_CONTINUE) {
		stage_drawings(level_id, operation_id);
	}
	if (!review_frame_owned) cw_sort_code();

	if (!review_frame_owned && !feedback_frame_owned && !ifb_is_active() &&
	    sb_chk_click_stage_btn() == true &&
	    !ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		int clicked_button = identify_clicked_stage_button();
		/* Only STOP may interrupt pending validation; it cancels it. */
		if (flags.validation != STAGE_VALIDATION_VALIDATING ||
		    clicked_button == STOP) {
			flag_handler(&flags, clicked_button);
		}
	}

	if (!review_frame_owned && !feedback_frame_owned && !ifb_is_active()) {
		mc_start_execution(flags.play);
	}

	if (review_frame_owned || feedback_frame_owned || ifb_is_active()) {
		/* Keep the pending edit and execution state unchanged for this modal frame. */
	} else if (flags.stop == true && flags.stop_enabled == true) {
		reset_level(&flags);
	} else if (flags.non_stop == false ||
	           ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		hold_line = edit_code(level_id, &flags);
		lv_set_hold_line(hold_line);
	} else if (flags.play == true &&
	           !ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		mc_run_code();
	} else if (flags.step == true &&
	           !ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		mc_run_code();
		flags.step = !mc_get_step_ended();
	}
	int op_flag = mc_get_operation_flag();
	if (!review_frame_owned && op_flag != NO_OPERATION && op_flag != MC_WIN) {
		flags.play = false;
		flags.step = false;
	} else if (!review_frame_owned && op_flag == NO_OPERATION &&
	           flags.validation == STAGE_VALIDATION_INACTIVE &&
	           mc_get_run_ended() == true &&
	           flags.step_fst == true &&
	           wc_is_satisfied() == true) {
		if (flags.inspecting) {
			/*
			 * The unchanged program already failed on this input, so the
			 * visible and headless results disagree: withhold completion
			 * instead of validating again.
			 */
			flags.play       = false;
			flags.step       = false;
			flags.validation = STAGE_VALIDATION_UNAVAILABLE;
			mc_set_operation_flag(VALIDATION_UNAVAILABLE);
		} else {
			begin_validation(level_id, &flags, cur_time);
		}
	}
	if (!review_frame_owned &&
	    flags.validation == STAGE_VALIDATION_VALIDATING) {
		advance_validation(level_id, &flags);
	}

	if (!review_frame_owned && back_to_level_selection == true) {
		rr_reset_state();
		ret_val = get_post_level_destination(level_id, continued_after_win);
		reset_level(&flags);
		destroy_level(&flags);
		electron_init = false;
		aa_electron_fx_destroy(fx);
	}

	rm_render_rst_menu(rm_chk_rst_menu_state());
	em_render_escape_menu(em_get_escape_state());
	trv_finish_frame(g_tutorial_review);

	// sb_display_escape_menu(em_get_escape_state());
	return ret_val;
}
