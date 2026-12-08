#include <assert.h>
#include <stdbool.h>
#include "levels_lv.h"
#include "gameplay/interaction_rules_ir.h"
#include "registers_rg.h"
#include "instruction_window_iw.h"
#include "code_window_cw.h"
#include "code_edit_ce.h"
#include "code_line_cl.h"
#include "stage_buttons_sb.h"
#include "text_tx.h"
#include "arrow_ar.h"
#include "immediates_im.h"
#include "file_fl.h"
#include "game_mechanics_mc.h"
#include "mouse_ms.h"
#include "tutorial_tr.h"
#include "gameplay/code_state_cs.h"
#include "gameplay/level_presentation_lp.h"
#include "gameplay/operand_highlights_oh.h"

// Exceptions of the selection of the code
#define NO_EXCEPTION IR_NO_EXCEPTION
#define INS_EXCEPTION IR_INSTRUCTION_EXCEPTION
#define OP1_LAST IR_OPERAND_1_LAST
#define OP2_LAST IR_OPERAND_2_LAST

const int LV_SECTOR_1_START = 8;
const int LV_SECTOR_2_START = 16;
const int LV_SECTOR_3_START = 24;
const int LV_SECTOR_4_START = 32;
const int LV_SECTOR_LV_QTY  = 8;


static void level_generic(void);
static void level_16(void);
static bool check_display_reg_lv_arrow(void);
static int  check_display_buf_arrow(void);
static bool chk_display_imm_up_arrow(void);
static void draw_regs_arrow(bool show_arrows);
static void draw_bufs_arrow(int buf_id);
static void draw_im_up_arrow(bool show_arrows);
static void set_code_editable(bool state, int exception);
static void set_buf_selectable(bool state);
static void set_reg_selectable(bool state);
static void set_arrange_enabled(bool state);
static void draw_contextual_features(float animation_limit);

/* Function: lv_is_reg_selectable
 * ----------------------------------------------------------------------------
 * Returns a boolean with the value to check if registers are selectable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Boolean indicating if the regs is editable
 */
bool lv_is_reg_selectable(void) { return ir_is_register_selectable(); }

/* Function: set_reg_selectable
 * ----------------------------------------------------------------------------
 * Sets the reg global variable to be selectable
 *
 * Arguments:
 *	state: boolean to which the variable will be set
 *
 * Return:
 *	Void.
 */
static void set_reg_selectable(bool state)
{
	ir_set_register_selectable(state);
}

/* Function: lv_is_buf_selectable
 * ----------------------------------------------------------------------------
 * Returns a boolean with the value to check if buffer are selectable
 *
 * Arguments:
 *	state: boolean to which the variable will be set
 *
 * Return:
 *	Boolean indicating if the code is editable
 */
bool lv_is_buf_selectable(void) { return ir_is_buffer_selectable(); }

/* Function: set_buf_selectable
 * ----------------------------------------------------------------------------
 * Sets the buf global variable
 *
 * Arguments:
 *	void.
 *
 * Return:
 *	Void.
 */
static void set_buf_selectable(bool state) { ir_set_buffer_selectable(state); }

/* Function: lv_is_arrange_enabled
 * ----------------------------------------------------------------------------
 * Returns a boolean with the value to check if instruction arranging is enabled
 *
 * Arguments:
 *	state: boolean to which the variable will be set
 *
 * Return:
 *	Boolean indicating if the arrange is enabled
 */
bool lv_is_arrange_enabled(void) { return ir_is_arrange_enabled(); }

/* Function: set_arrange_enabled
 * ----------------------------------------------------------------------------
 * Sets the arrange_enabled global variable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static void set_arrange_enabled(bool state) { ir_set_arrange_enabled(state); }

/* Function: lv_is_del_enabled
 * ----------------------------------------------------------------------------
 * Returns a boolean with the value to check if line deleting is enabled
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Boolean indicating if the delete is enabled
 */
bool lv_is_del_enabled(void) { return ir_is_delete_enabled(); }

/* Function: set_del_enabled
 * ----------------------------------------------------------------------------
 * Sets the arrange_enabled global variable
 *
 * Arguments:
 *	state: state to which the global variable will be set
 *
 * Return:
 *	Void.
 */
static void set_del_enabled(bool state) { ir_set_delete_enabled(state); }

/* Function: lv_init_stage_code
 * ----------------------------------------------------------------------------
 * Generates the instructions of the levels that have starting code
 *
 * Arguments:
 *	level_id: id of the level that the instructions will be generated
 *
 * Return:
 *	Void.
 */
void lv_init_stage_code(int level_id)
{
	assert(level_id < LV_LEVEL_MAX && level_id >= 0 && "Invalid level value");

	if (level_id == LV_LEVEL_1) {
		char i1[] = FL_L1_CODE_1;
		char i2[] = FL_L1_CODE_2;
		char i3[] = FL_L1_CODE_3;
		cw_add_saved_line(i1);
		cw_add_saved_line(i2);
		cw_add_saved_line(i3);
		ar_init_arrow(AR_CODE);
	} else if (level_id == LV_LEVEL_8) {
		char i1[] = FL_L8_CODE_1;
		char i2[] = FL_L8_CODE_2;
		cw_add_saved_line(i1);
		cw_add_saved_line(i2);
	}
}

/* Function: lv_is_code_editable
 * ----------------------------------------------------------------------------
 * Returns a boolean with the value to check if the code could be editable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Boolean indicating if the code is editable
 */
bool lv_is_code_editable(void) { return ir_is_code_editable(); }

/* Function: set_code_editable
 * ----------------------------------------------------------------------------
 * Sets the code global variable that indicates if code should be editable.
 * The editable does not allows selection from instruction nor code box.
 *
 * Arguments:
 *	state: true or false indicating if the code is editable
 *	exception: The exception of the line that will be editable
 *
 * Return:
 *	Void.
 */
static void set_code_editable(bool state, int exception)
{
	ir_set_code_editable(state, exception);
}

/* Function: level_16
 * -----------------------------------------------------------------------------
 * This functions handles all the special cases of the tutorial of level 10
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
static void level_16(void)
{
	if (sb_chk_rst_esc_menu_active() == true) {
		return;
	}
}

static void level_generic(void)
{
	draw_contextual_features(cw_get_challenge_highlight_limit());
	tr_render_current();
}

/* Level configs disable availability highlights and STEP/FAST controls only
 * because a tutorial guides operand choice and introduces execution there;
 * without tutorials, every level provides them. */
static bool lv_is_tutorial_gated_feature_active(bool level_enabled)
{
	return !tr_are_tutorials_enabled() || level_enabled;
}

void lv_prepare_level_frame(int level, int operation_id)
{
	if (tr_is_review_suspended()) {
		oh_clear();
		return;
	}
	/* Updated before the menu return so a Tutorials toggle applies at once. */
	sb_set_step_btns_avail(
		lv_is_tutorial_gated_feature_active(lp_are_step_controls_enabled()));
	if (sb_chk_rst_esc_menu_active()) {
		oh_clear();
		return;
	}

	cs_context_t context = cs_capture_context();
	if (level >= LV_LEVEL_0 && level <= LV_LEVEL_15) {
		/* Tutorial effects must be active before availability is derived. */
		tr_update(&context);
	}

	bool selection_possible = operation_id == NO_OPERATION &&
	                          cw_check_code_sorted() &&
	                          !context.holding_instruction && !context.playing;
	oh_update(
		lv_is_tutorial_gated_feature_active(lp_are_operand_highlights_enabled()),
		selection_possible);
}

static void draw_contextual_features(float animation_limit)
{
	if (lp_are_register_hints_enabled()) {
		draw_regs_arrow(check_display_reg_lv_arrow());
	}

	if (lp_are_buffer_hints_enabled()) {
		draw_bufs_arrow(check_display_buf_arrow());
	}

	if (lp_are_immediate_hints_enabled()) {
		draw_im_up_arrow(chk_display_imm_up_arrow());
	}

	if (lp_are_flag_boxes_visible()) {
		rg_draw_flag_boxes(animation_limit);
	}
}

/* Function: check_display_reg_lv_arrow
 * -----------------------------------------------------------------------------
 * Analize the state of the operands to determine if the register arrow should
 * be displayed
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	The id of the operand that the arrow must be shown
 */
static int check_display_buf_arrow(void)
{
	int display_ar = NO_OPERAND;
	if (cw_check_code_sorted() == true &&
	    ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		code_line_t *l = cw_get_code_line_pending_operand();
		if (l->ins->id != JMP && l->ins->id != LABEL) {
			operand_t o;
			o.id = IB;
			if (cl_is_op_compatible(&o, l) == true) {
				display_ar = IB;
			}
			o.id = OB;
			if (cl_is_op_compatible(&o, l) == true) {
				display_ar = OB;
			}
		}
	}
	return display_ar;
}

/* Function: draw_bufs_arrow
 * -----------------------------------------------------------------------------
 * Function that verifies according to the flags if the bufs arrows must
 * be drawn
 *
 * Arguments:
 * 	buf_id: true displays arros, false does not show arrows.
 *
 * Return:
 *	Void.
 */
static void draw_bufs_arrow(int buf_id)
{
	switch (buf_id) {
	case IB:
			ar_display_arrow(AR_IB, cw_get_challenge_highlight_limit());
		break;
	case OB:
			ar_display_arrow(AR_OB, cw_get_challenge_highlight_limit());
		break;
	default:
		break;
	}
}

/* Function: check_display_reg_lv_arrow
 * -----------------------------------------------------------------------------
 * Analize the state of the operands to determine if the register arrow should
 * be displayed
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if the pointing arrow to the registers should be displayed
 */
static bool check_display_reg_lv_arrow(void)
{
	bool display_ar = false;
	if (cw_check_code_sorted() == true &&
	    ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		code_line_t *l = cw_get_code_line_pending_operand();
		if (l->ins->id != JMP && l->ins->id != LABEL) {
			operand_t o;
			o.id       = RAX;
			display_ar = cl_is_op_compatible(&o, l);
		}
	}
	return display_ar;
}

/* Function: chk_display_imm_up_arrow
 * -----------------------------------------------------------------------------
 * Analize the state of the operands to determine if the immediate arrow should
 * be displayed
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if the pointing arrow to the registers should be displayed
 */
static bool chk_display_imm_up_arrow(void)
{
	bool display_ar = false;
	if (cw_check_code_sorted() == true &&
	    ce_has_pending_operand(cw_get_code_program(), CE_PENDING_ANY)) {
		code_line_t *l = cw_get_code_line_pending_operand();
		if (l->ins->id != JMP && l->ins->id != LABEL) {
			operand_t o;
			o.id       = IMMUP0;
			display_ar = cl_is_op_compatible(&o, l);
		}
	}
	return display_ar;
}

/* Function: draw_regs_arrow
 * -----------------------------------------------------------------------------
 * Function that verifies according to the flags if the register arrows must
 * be drawn
 *
 * Arguments:
 * 	show_arrow: true displays arros, false does not show arrows.
 *
 * Return:
 *	Void.
 */
static void draw_regs_arrow(bool show_arrows)
{
	if (show_arrows == true) {
			ar_display_arrow(AR_REG, cw_get_challenge_highlight_limit());
	}
}

/* Function: draw_im_up_arrow
 * -----------------------------------------------------------------------------
 * Function that verifies according to the flags if the register arrows must
 * be drawn
 *
 * Arguments:
 * 	show_arrow: true displays arros, false does not show arrows.
 *
 * Return:
 *	Void.
 */
static void draw_im_up_arrow(bool show_arrows)
{
	if (show_arrows == true) {
			ar_display_arrow(AR_IMM_UP, cw_get_challenge_highlight_limit());
	}
}

/* Function: lv_get_level_instructions_limit
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	Void.
 *
 * Return:
 *	The limit number of instructions for the level
 */
int lv_get_level_instructions_limit(void) { return ir_get_instruction_limit(); }

/* Function: lv_set_level_instructions_limit
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	Limit: The quantity of the instructions that the level will allow
 *
 * Return:
 *	void
 */
void lv_set_level_instructions_limit(int limit)
{
	ir_set_instruction_limit(limit);
}

/* Function: lv_init_level_assets
 *------------------------------------------------------------------------------
 * Initializes the assets and textures required for a level
 *
 * Arguments:
 *	level: The level which the assets will be initialized.
 *
 * Return:
 *	Void.
 */
void lv_init_level_assets(int level)
{
	assert(level < LV_LEVEL_MAX && level >= 0 && "Invalid level value");
	set_arrange_enabled(true);
	set_del_enabled(true);
	set_code_editable(true, NO_EXCEPTION);
	set_buf_selectable(true);
	set_reg_selectable(true);
}

/* Function: lv_upd_level_assets
 *------------------------------------------------------------------------------
 * Updates the selected game assets when a change in game state requires it.
 *
 * Arguments:
 *	level: The speficic level that is goin to have the drawing.
 *
 * Return:
 *	Void.
 */
void lv_upd_level_assets(int level)
{
	assert(level < LV_LEVEL_MAX && level >= 0 && "Invalid level value");

	switch (level) {
	case LV_LEVEL_2:
		ar_init_arrow(AR_CODE);
		break;
	default:
		break;
	}
}
/* Function: lv_level_drawings
 *------------------------------------------------------------------------------
 * This functions draws the specific characteristics of a level, like where
 * each of the avatars are able to reach.
 *
 * Arguments:
 *	level: The speficic level that is goin to have the drawing.
 *
 * Return:
 *	Void.
 */
void lv_level_drawings(int level)
{
	assert(level < LV_LEVEL_MAX && level >= 0 && "Invalid level value");

	if (sb_chk_rst_esc_menu_active() == true) {
		return;
	}
	switch (level) {
	case LV_LEVEL_0:
	case LV_LEVEL_1:
	case LV_LEVEL_2:
	case LV_LEVEL_3:
	case LV_LEVEL_4:
	case LV_LEVEL_5:
	case LV_LEVEL_6:
	case LV_LEVEL_7:
	case LV_LEVEL_8:
	case LV_LEVEL_9:
	case LV_LEVEL_10:
	case LV_LEVEL_11:
	case LV_LEVEL_12:
	case LV_LEVEL_13:
	case LV_LEVEL_14:
	case LV_LEVEL_15:
		level_generic();
		break;
	case LV_LEVEL_16:
		level_16();
		break;

	default:
		rg_draw_flag_boxes(cw_get_challenge_highlight_limit());
		sb_set_step_btns_avail(true);
		im_set_imm_up_avail(true);
		draw_bufs_arrow(check_display_buf_arrow());
		draw_im_up_arrow(chk_display_imm_up_arrow());
		draw_regs_arrow(check_display_reg_lv_arrow());
	}
}
