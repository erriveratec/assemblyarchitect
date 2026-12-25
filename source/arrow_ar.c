
#include "arrow_ar.h"
#include "aux.h"

#include <SDL2/SDL_stdinc.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<assert.h>
#include "ui/value_box_vb.h"
#include"draw_dw.h"
#include"instruction_window_iw.h"
#include"code_window_cw.h"
#include "code_window_cw_internal.h"
#include "code_program_cp.h"
#include"stage_buttons_sb.h"
#include"buffers_bf.h"
#include"registers_rg.h"
#include "dimensions_dm.h"
#include "ui/run_result_rr_internal.h"
#include "immediates_im.h"
#include "ui/typography_ty.h"
#include "ui/ui_metrics_um.h"
#include "gameplay/highlight_animation_ha.h"

static const Uint32 ARROW_H = 45;
static const Uint32 ARROW_W = 45;
enum { OP2_ARROW_VERTICAL_CLEARANCE_DESIGN_PX = 8 };

texture_t *g_lv_arrow;
texture_t *g_ib_arrow;
texture_t *g_ob_arrow;
texture_t *g_exec_arrow;
texture_t *g_reg_arrow;
texture_t *g_imm_up_arrow;

static arrow_t g_arrow_ins; 
static arrow_t g_arrow_ins_minus; 
static arrow_t g_arrow_drop;
static arrow_t g_arrow_play;
static arrow_t g_arrow_step;
static arrow_t g_arrow_fast;
static arrow_t g_arrow_code_line;
static arrow_t g_arrow_del;
static arrow_t g_arrow_op2;
static arrow_t g_arrow_error;
static arrow_t g_arrow_challenge;
static arrow_t g_arrow_ib;
static arrow_t g_arrow_ob;
static arrow_t g_arrow_exec;
static arrow_t g_arrow_regs;
static arrow_t g_arrow_zf; 
static arrow_t g_arrow_imm_up;

typedef enum highlight_target_t {
	HIGHLIGHT_NONE,
	HIGHLIGHT_INSTRUCTION,
	HIGHLIGHT_CODE_BOX,
	HIGHLIGHT_CHALLENGE,
	HIGHLIGHT_INPUT_BUFFER,
	HIGHLIGHT_OUTPUT_BUFFER,
	HIGHLIGHT_REGISTERS,
	HIGHLIGHT_STEP,
	HIGHLIGHT_FAST,
	HIGHLIGHT_IMMEDIATES,
	HIGHLIGHT_ZERO_FLAG
} highlight_target_t;

/* Mapped arrows use their target's normalized highlight progress.
 * AR_PLAY stays on the shared highlight clock when its code-box target is
 * inactive, so highlight visibility cannot alter its phase. Other mapped
 * arrows retain their required-provider behavior. HIGHLIGHT_NONE arrows use
 * private motion where applicable.
 * AR_ERROR maps to the output-buffer target used by its current presentation.
 */
static const highlight_target_t g_arrow_highlight_targets[ARROW_ID_COUNT] = {
	[AR_INS] = HIGHLIGHT_INSTRUCTION,
	[AR_INS_MINUS] = HIGHLIGHT_INSTRUCTION,
	[AR_DROP] = HIGHLIGHT_CODE_BOX,
	[AR_PLAY] = HIGHLIGHT_CODE_BOX,
	[AR_STEP] = HIGHLIGHT_STEP,
	[AR_FAST] = HIGHLIGHT_FAST,
	[AR_CODE] = HIGHLIGHT_CODE_BOX,
	[AR_DEL] = HIGHLIGHT_CODE_BOX,
	[AR_OP2] = HIGHLIGHT_CODE_BOX,
	[AR_ERROR] = HIGHLIGHT_OUTPUT_BUFFER,
	[AR_CHALLENGE] = HIGHLIGHT_CHALLENGE,
	[AR_IB] = HIGHLIGHT_INPUT_BUFFER,
	[AR_OB] = HIGHLIGHT_OUTPUT_BUFFER,
	[AR_EXEC] = HIGHLIGHT_NONE,
	[AR_REG] = HIGHLIGHT_REGISTERS,
	[AR_ZF] = HIGHLIGHT_ZERO_FLAG,
	[AR_IMM_UP] = HIGHLIGHT_IMMEDIATES
};
_Static_assert(sizeof(g_arrow_highlight_targets) /
	                   sizeof(g_arrow_highlight_targets[0]) == ARROW_ID_COUNT,
	               "Arrow highlight mapping must cover every arrow ID");

static void initialize_ins_arrow(void);
static void initialize_drop_arrow(void);
static void initialize_play_arrow(void);
static void initialize_code_line_arrow(void);
static void initialize_del_arrow(void);
static void initialize_op2_arrow(void);
static void initialize_error_arrow(void);
static void initialize_challenge_arrow(void);
static void initialize_ib_arrow(void);
static void initialize_ob_arrow(void);
static void initialize_regs_arrow(void);
static void initialize_zf_arrow(void);
static void initialize_imm_up_arrow(void);
bool ar_move_execution_arrow(int instruction_number);
SDL_Rect ar_get_arrow_wh(void);
static arrow_t *get_arrow_by_id(int arrow_id);
static bool get_highlight_progress(const arrow_t *arrow, float *progress,
								  float animation_limit);
static bool get_arrow_animation_progress(arrow_t *arrow,
										 float animation_limit,
										 float *progress);
static bool arrow_uses_shared_highlight_phase(int arrow_id);
static bool arrow_has_highlight_provider(int arrow_id);
static bool get_stage_button_highlight_progress(int button_id,
												float *progress,
												float animation_limit);
static void initialize_motion_pulse(arrow_t *arrow, float animation_limit);
static float get_private_motion_progress(arrow_t *arrow,
										 float animation_limit);
static void position_arrow(arrow_t *arrow, float progress);
static void draw_arrow(arrow_t *arrow);
static void animate_arrow(arrow_t *arrow, float animation_limit);


/* Function: ar_get_arrow_wh
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the object. 
 * 
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
SDL_Rect ar_get_arrow_wh(void)
{
	SDL_Rect b;
	b.w = ARROW_W;
	b.h = ARROW_H;
	b.x = 0;
	b.y = 0;
	return b;
}

/* Function: display_arrow_registers
 * -----------------------------------------------------------------------------
 * Animate with a moving arrow the registers available for selection
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
static void display_arrow_registers()
{
	List *registers = rg_get_register_list();
	assert(registers != NULL && "Invalid pointer");
	SDL_Rect cb = cl_get_code_button_size();
	int i = 0;
	LIST_FOREACH(registers, first, next, cur){ 
		reg_t *c = cur->value;
		g_arrow_regs.box.y = c->b->r.y + (cb.h - g_arrow_regs.box.h)/2; 
		g_arrow_regs.travel = 0;
		animate_arrow(&g_arrow_regs, dw_get_animation_limit());
		i++;
	}
	g_arrow_regs.travel = g_arrow_regs.box.w;
	animate_arrow(&g_arrow_regs, dw_get_animation_limit());
}*/

static int get_execution_arrow_target_y(int instruction_number)
{
	SDL_Rect arrow_size = ar_get_arrow_wh();
	SDL_Rect code_button = cl_get_code_button_size();
	int instruction_y = cw_get_instruction_y_coord(instruction_number);
	return instruction_y + (code_button.h - arrow_size.h) / 2;
}

/* Function: ar_move_execution_arrow
 * -----------------------------------------------------------------------------
 * Arguments:
 *	instruction_number: The number of the current instruction being executed
 *
 * Return:
 * 	True when the arrow is aligned and its row is revealed
 */
bool ar_move_execution_arrow(int instruction_number)
{
	int code_size = cp_count(cw_get_code_program());
	assert(code_size > 0  && "Code size is invalid");
	assert(instruction_number <= code_size && 
		   "Instruction number is incorrect");
	
	bool in_final_position = false;

	int code_y = cw_get_instruction_y_coord(0);
	g_arrow_exec.box.y = code_y + g_arrow_exec.code_offset_y;
	int y = get_execution_arrow_target_y(instruction_number);
	
	int mdelta = ax_get_arrow_move_delta();
	if (g_arrow_exec.box.y < y){
		int delta = ax_get_movement_delta(g_arrow_exec.box.y, y, mdelta);
		g_arrow_exec.box.y += delta;
	} else if (g_arrow_exec.box.y > y){
		int delta = ax_get_movement_delta(g_arrow_exec.box.y, y, mdelta);
		g_arrow_exec.box.y -= delta;
	}
	g_arrow_exec.code_offset_y = g_arrow_exec.box.y - code_y;
	if (g_arrow_exec.box.y == y) {
		in_final_position = true;
	}
	SDL_Rect button = cl_get_code_button_size();
	SDL_Rect row = {
		.y = g_arrow_exec.box.y + g_arrow_exec.box.h / 2 - button.h / 2,
		.h = button.h
	};
	bool revealed = cw_scroll_to_reveal(row);
	return in_final_position && revealed;
}


/* Function: ar_reset_execution_arrow
 * -------------------------------------
 * Arguments:
 * 	void.
 *
 * Return:
 *	void.
 */
void ar_reset_execution_arrow(void)
{
	SDL_Rect cb = cw_get_stage_code_box();
	SDL_Rect a = ar_get_arrow_wh();
	g_arrow_exec.arrow_id = AR_EXEC;
	
	g_arrow_exec.box.x = cb.x - a.w;
	g_arrow_exec.box.y = get_execution_arrow_target_y(0);
	g_arrow_exec.code_offset_y =
		g_arrow_exec.box.y - cw_get_instruction_y_coord(0);
	g_arrow_exec.box.w = a.w;
	g_arrow_exec.box.h = a.h;
	g_arrow_exec.texture = g_exec_arrow;
	g_arrow_exec.in_place = true;
	g_arrow_exec.visible = true;
	g_arrow_exec.startx = g_arrow_exec.box.x;
	g_arrow_exec.starty = g_arrow_exec.box.y;	
	g_arrow_exec.dir = AR_RIGHT;
	g_arrow_exec.travel = 0;

}

/* Function: ar_hide_execution_arrow
 * -------------------------------------
 * Arguments:
 * 	void.
 *
 * Return:
 *	void.
 */
void ar_hide_execution_arrow(void)
{
	g_arrow_exec.visible = false;

}

/* Function: initialize_reg_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_regs_arrow(void)
{
	SDL_Rect rb = rg_get_register_box();
	SDL_Rect a = ar_get_arrow_wh();
	int text_h = ty_stage_label_height();
	SDL_Rect heading = rg_get_heading_bounds();

	g_arrow_regs.box.x = heading.x + heading.w/2 - a.w/2;
	g_arrow_regs.box.y = rb.y - 2*text_h - a.h;
	g_arrow_regs.box.w = a.w;
	g_arrow_regs.box.h = a.h;
	g_arrow_regs.travel = a.w;
	g_arrow_regs.starty = g_arrow_regs.box.y;
	g_arrow_regs.dir = AR_DOWN;
	g_arrow_regs.in_place = false;
	g_arrow_regs.texture = g_reg_arrow;
	g_arrow_regs.visible =  true;
	SDL_SetTextureColorMod(g_arrow_regs.texture->texture, 255, 0, 0);
}

/* Function: initialize_zf_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_zf_arrow(void)
{
	SDL_Rect rb = rg_get_flag_value_box_by_id(ZF).box;
	SDL_Rect a = ar_get_arrow_wh();
	
	g_arrow_zf.box.x = rb.x + rb.w + a.h;
	g_arrow_zf.box.y = rb.y + rb.h/2 - a.w/2;
	g_arrow_zf.box.w = a.w;
	g_arrow_zf.box.h = a.h;
	g_arrow_zf.travel = a.w;
	g_arrow_zf.startx = g_arrow_zf.box.x;
	g_arrow_zf.starty = g_arrow_zf.box.y;
	g_arrow_zf.dir = AR_LEFT;
	g_arrow_zf.in_place = false;
	g_arrow_zf.texture = g_reg_arrow;
	g_arrow_zf.visible =  true;
	SDL_SetTextureColorMod(g_arrow_zf.texture->texture, 255, 0, 0);
}

/* Function: initialize_reg_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_imm_up_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect label_bounds = im_get_label_bounds();
	SDL_Rect grid_bounds = im_get_grid_bounds();
	SDL_Rect vb = vb_get_size();
	int x = label_bounds.x + label_bounds.w / 2;

	g_arrow_imm_up.box.x = x - a.w/2;
	g_arrow_imm_up.box.y = grid_bounds.y + label_bounds.h + 2*vb.h + a.h;
	g_arrow_imm_up.box.w = a.w;
	g_arrow_imm_up.box.h = a.h;
	g_arrow_imm_up.travel = a.w;
	g_arrow_imm_up.starty = g_arrow_imm_up.box.y;
	g_arrow_imm_up.dir = AR_UP;
	g_arrow_imm_up.in_place = false;
	g_arrow_imm_up.texture = g_imm_up_arrow;
	g_arrow_imm_up.visible =  true;
	SDL_SetTextureColorMod(g_arrow_imm_up.texture->texture, 255, 0, 255);
}


/* Function: initialize_ins_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_ins_arrow(void)
{
	int size = iw_get_instruction_list_size();
	SDL_Rect ir = iw_get_instruction_rect_by_pos(size - 1);
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect code_button = cl_get_code_button_size();
	float max_scale = 1.0f +
	                  (float)dw_get_animation_limit() / code_button.h;
	int max_instruction_right = ir.x + ir.w / 2 +
	                             (int)(ir.w * max_scale / 2.0f);
	int arrow_gap = a.w / 16;
	g_arrow_ins.travel = a.h;
	g_arrow_ins.box.x = max_instruction_right + arrow_gap;
	g_arrow_ins.box.y = ir.y + ir.h/2 - a.h/2;
	g_arrow_ins.box.w = a.w; 
	g_arrow_ins.box.h = a.h;
	g_arrow_ins.startx = g_arrow_ins.box.x;
	g_arrow_ins.starty = g_arrow_ins.box.y;
	g_arrow_ins.dir = AR_LEFT;
	g_arrow_ins.progress_from_positive_side = true;
	g_arrow_ins.in_place = false;
	g_arrow_ins.visible =  true;
	g_arrow_ins.texture =  g_lv_arrow;
}

/* Function: initialize_ins_minus_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_ins_minus_arrow(void)
{
	int size = iw_get_instruction_list_size();
	
	SDL_Rect ir;
	if ((size - 2) < 0){
		ir = iw_get_instruction_rect_by_pos(size - 1);
	} else {
		ir = iw_get_instruction_rect_by_pos(size - 2);
	}
	SDL_Rect a = ar_get_arrow_wh();
	g_arrow_ins_minus.box.x = ir.x + ir.w + a.w/2; 
	g_arrow_ins_minus.box.y = ir.y + ir.h/2 - a.h/2;
	g_arrow_ins_minus.box.w = a.w; 
	g_arrow_ins_minus.box.h = a.h;
	g_arrow_ins_minus.startx = g_arrow_ins_minus.box.x;
	g_arrow_ins_minus.starty = g_arrow_ins_minus.box.y;
	g_arrow_ins_minus.travel = a.h;			
	g_arrow_ins_minus.dir = AR_LEFT;
	g_arrow_ins_minus.in_place = false;
	g_arrow_ins_minus.visible =  true;
	g_arrow_ins_minus.texture =  g_lv_arrow;
}



/* Function: initialize_code_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_drop_arrow(void)
{
	SDL_Rect slot;
	SDL_Rect line_number;
	g_arrow_drop.visible = false;
	if (!cw_get_append_insertion_slot_rect(&slot) ||
	    !cw_get_append_line_number_rect(&line_number)) {
		return;
	}

	SDL_Rect a = ar_get_arrow_wh();
	if (a.w <= 0 || a.h <= 0 || g_lv_arrow == NULL ||
	    g_lv_arrow->w <= 0 || g_lv_arrow->h <= 0) {
		return;
	}
	int rendered_width = ax_get_texture_w_fit_h(a.h, g_lv_arrow);
	int clearance = um_padding_horizontal();
	int64_t tip_x = (int64_t)line_number.x - clearance;
	int64_t start_x = tip_x - a.w - rendered_width;
	int64_t center_y = (int64_t)slot.y + ((int64_t)slot.h - a.h) / 2;
	if (rendered_width <= 0 || clearance < 0 ||
	    start_x < INT_MIN || start_x > INT_MAX ||
	    center_y < INT_MIN || center_y > INT_MAX) {
		return;
	}

	g_arrow_drop.box.x = (int)start_x;
	g_arrow_drop.box.y = (int)center_y;
	g_arrow_drop.box.w = a.w;
	g_arrow_drop.box.h = a.h;
	g_arrow_drop.in_place = false;
	g_arrow_drop.visible = true;
	g_arrow_drop.startx = g_arrow_drop.box.x;
	g_arrow_drop.starty = g_arrow_drop.box.y;
	g_arrow_drop.travel = a.w;
	g_arrow_drop.dir = AR_RIGHT;
	g_arrow_drop.texture = g_lv_arrow;
}

/* Function: initialize_play_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_play_arrow(void)
{
	SDL_Rect sb = sb_get_stage_btns();
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect play_btn = sb_get_sb_rect(PLAY);
	g_arrow_play.arrow_id = AR_PLAY;
	g_arrow_play.box.w = a.w;	
	g_arrow_play.box.h = a.h;
	g_arrow_play.box.x = play_btn.x + (play_btn.w - a.w)/2;
	g_arrow_play.box.y = sb.y - 2*a.h;
	g_arrow_play.in_place = false;
	g_arrow_play.visible = true;
	g_arrow_play.startx = sb.x;
	g_arrow_play.starty = g_arrow_play.box.y;	
	g_arrow_play.travel = a.h;	
	g_arrow_play.dir = AR_DOWN;
	g_arrow_play.progress_from_positive_side = false;
	g_arrow_play.highlight_progress_inverted = false;
	g_arrow_play.motion_initialized = false;
	g_arrow_play.texture = g_lv_arrow;
}

/* Function: initialize_step_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_step_arrow(void)
{
	SDL_Rect sb = sb_get_stage_btns();
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect step_btn = sb_get_sb_rect(STEP);
	g_arrow_step.box.w = a.w;	
	g_arrow_step.box.h = a.h;
	g_arrow_step.box.x = step_btn.x + (step_btn.w - a.w)/2;
	g_arrow_step.box.y = sb.y - 2*a.h;
	g_arrow_step.in_place = false;
	g_arrow_step.visible = true;
	g_arrow_step.startx = sb.x;
	g_arrow_step.starty = g_arrow_play.box.y;	
	g_arrow_step.travel = a.h;	
	g_arrow_step.dir = AR_DOWN;
	g_arrow_step.texture = g_lv_arrow;
}

/* Function: initialize_fast_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_fast_arrow(void)
{
	SDL_Rect sb = sb_get_stage_btns();
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect fast_btn = sb_get_sb_rect(FAST);
	g_arrow_fast.box.w = a.w;	
	g_arrow_fast.box.h = a.h;
	g_arrow_fast.box.x = fast_btn.x + (fast_btn.w - a.w)/2;
	g_arrow_fast.box.y = sb.y - 2*a.h;
	g_arrow_fast.in_place = false;
	g_arrow_fast.visible = true;
	g_arrow_fast.startx = sb.x;
	g_arrow_fast.starty = g_arrow_play.box.y;	
	g_arrow_fast.travel = a.h;	
	g_arrow_fast.dir = AR_DOWN;
	g_arrow_fast.texture = g_lv_arrow;
}


/* Function: initialize_code_line_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_code_line_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	int pos = cp_count(cw_get_code_program()) - 1;

	if (pos >= 0){
		SDL_Rect cl = cw_get_code_line_coord_at_pos(CW_INS, pos);
		g_arrow_code_line.box.x = cl.x + a.w/2;
		g_arrow_code_line.box.y = cl.y + cl.h;
	} else {
		g_arrow_code_line.box.x = 0;
		g_arrow_code_line.box.y = 0;
	}
	g_arrow_code_line.box.w = a.w;	
	g_arrow_code_line.box.h = a.h;
	g_arrow_code_line.in_place = false;
	g_arrow_code_line.visible = true;
	g_arrow_code_line.startx = g_arrow_code_line.box.x;
	g_arrow_code_line.starty = g_arrow_code_line.box.y;
	g_arrow_code_line.travel = a.h;	
	g_arrow_code_line.dir = AR_UP;
	g_arrow_code_line.texture = g_lv_arrow;

}

/* Function: initialize_del_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_del_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect cb = cw_get_stage_code_box();
	SDL_Rect tb = cw_get_text_box_rect();
	g_arrow_del.box.x = cb.x + cb.w;
	g_arrow_del.box.y = tb.y + tb.h/2;
	g_arrow_del.box.w = a.w;
	g_arrow_del.box.h = a.h;
	g_arrow_del.in_place = false;
	g_arrow_del.visible = true;
	g_arrow_del.startx = g_arrow_del.box.x;
	g_arrow_del.starty = g_arrow_del.box.y;
	g_arrow_del.travel = a.w;
	g_arrow_del.dir = AR_RIGHT;
	g_arrow_del.highlight_progress_inverted = true;
	g_arrow_del.texture = g_lv_arrow;
}

/* Function: initialize_op2_arrow
 * -----------------------------------------------------------------------------
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_op2_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	int clearance = OP2_ARROW_VERTICAL_CLEARANCE_DESIGN_PX;
	
	int pos = 1;
	int size  = cp_count(cw_get_code_program());
	if (pos <= (size-1)){
		SDL_Rect cl = cw_get_code_line_coord_at_pos(CW_OP2, pos);
		g_arrow_op2.box.x = cl.x + a.w/2;
		g_arrow_op2.box.y = cl.y + cl.h/2 + clearance;
	} else{
		g_arrow_op2.box.x = 0;
		g_arrow_op2.box.y = 0;
	}
	g_arrow_op2.box.w = a.w;
	g_arrow_op2.box.h = a.h;
	g_arrow_op2.in_place = false;
	g_arrow_op2.visible = true;
	g_arrow_op2.startx = g_arrow_op2.box.x;
	g_arrow_op2.starty = g_arrow_op2.box.y;
	g_arrow_op2.travel = a.h;
	g_arrow_op2.dir = AR_UP;
	g_arrow_op2.texture = g_lv_arrow;
}

/* Function: initialize_op2_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_error_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect back_button;
	if (!rr_get_failure_back_button_rect(&back_button)) {
		g_arrow_error.visible = false;
		return;
	}
	int target_x = back_button.x - a.w;
	g_arrow_error.startx = target_x - a.w;
	g_arrow_error.box.x = g_arrow_error.startx;
	g_arrow_error.box.y = back_button.y + back_button.h / 2 - a.h / 2;
	g_arrow_error.box.w = a.w;
	g_arrow_error.box.h = a.h;
	g_arrow_error.in_place = false;
	g_arrow_error.visible = true;
	g_arrow_error.starty = g_arrow_error.box.y;
	g_arrow_error.travel = target_x - g_arrow_error.startx;
	g_arrow_error.dir = AR_RIGHT;
	g_arrow_error.texture = g_lv_arrow;
}


/* Function: initialize_challenge_arrow
 * -----------------------------------------------------------------------------
 * 
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_challenge_arrow(void)
{
	SDL_Rect a = ar_get_arrow_wh();
	SDL_Rect tb = cw_get_text_box_rect();
	SDL_Rect cb = cw_get_stage_code_box();
	g_arrow_challenge.box.x = cb.x + cb.w + a.w;
	g_arrow_challenge.box.y = tb.y + tb.h/2 - a.h/2;
	g_arrow_challenge.box.w = a.w;
	g_arrow_challenge.box.h = a.h;
	g_arrow_challenge.in_place = false;
	g_arrow_challenge.visible = true;
	g_arrow_challenge.startx = g_arrow_challenge.box.x;
	g_arrow_challenge.starty = g_arrow_challenge.box.y;
	g_arrow_challenge.travel = a.w;
	g_arrow_challenge.dir = AR_LEFT;
	g_arrow_challenge.texture = g_lv_arrow;
}

/* Function: initialize_ib_arrow
 * -----------------------------------------------------------------------------
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_ib_arrow(void)
{ 	
	SDL_Rect b =  bf_get_input_buffer_bounds();
	SDL_Rect dim = ar_get_arrow_wh();
	g_arrow_ib.box.x = b.x - 2*dim.w;
	g_arrow_ib.box.y = b.y + b.h/2 - dim.h/2;
	g_arrow_ib.box.w = dim.w;
	g_arrow_ib.box.h = dim.h;
	g_arrow_ib.startx = g_arrow_ib.box.x;
	g_arrow_ib.starty = g_arrow_ib.box.y;
	g_arrow_ib.dir = AR_RIGHT;
	g_arrow_ib.travel = b.x - g_arrow_ib.startx - dim.w;
	g_arrow_ib.in_place = false;
	g_arrow_ib.texture = g_ib_arrow;
	g_arrow_ib.visible = true;
	//SDL_SetTextureColorMod(g_arrow_ib.texture->texture, 255, 0, 255);
	SDL_SetTextureColorMod(g_arrow_ib.texture->texture, 255, 0, 0);

}


/* Function: initialize_ob_arrow
 * -----------------------------------------------------------------------------
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
static void initialize_ob_arrow(void)
{ 	
	SDL_Rect b =  bf_get_output_buffer_bounds();
	SDL_Rect dim = ar_get_arrow_wh();
	g_arrow_ob.box.x = b.x - 2*dim.w;
	g_arrow_ob.box.y = b.y + b.h/2 - dim.h/2;
	g_arrow_ob.box.w = dim.w;
	g_arrow_ob.box.h = dim.h;
	g_arrow_ob.startx = g_arrow_ob.box.x;
	g_arrow_ob.starty = g_arrow_ob.box.y;
	g_arrow_ob.dir = AR_RIGHT;
	g_arrow_ob.travel = b.x - g_arrow_ob.startx - dim.w;
	g_arrow_ob.in_place = false;
	g_arrow_ob.texture = g_ob_arrow;
	g_arrow_ob.visible = true;
	SDL_SetTextureColorMod(g_arrow_ob.texture->texture, 0, 255, 255);
	SDL_SetTextureColorMod(g_arrow_ob.texture->texture, 255, 0, 0);
}

/* Function: initialize_arrow
 * -----------------------------------------------------------------------------
 * Initialize all the corresponding arrows
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
void ar_initialize_arrows(void)
{
	SDL_SetTextureColorMod(g_lv_arrow->texture, 255, 0, 0);
	for (int arrow_id = AR_INS; arrow_id < ARROW_ID_COUNT; arrow_id++) {
		if (arrow_id != AR_EXEC) {
			ar_init_arrow(arrow_id);
		}
	}
}

static arrow_t *get_arrow_by_id(int arrow_id)
{
	switch (arrow_id) {
		case AR_INS:
			return &g_arrow_ins;
		case AR_INS_MINUS:
			return &g_arrow_ins_minus;
		case AR_DROP:
			return &g_arrow_drop;
		case AR_PLAY:
			return &g_arrow_play;
		case AR_STEP:
			return &g_arrow_step;
		case AR_FAST:
			return &g_arrow_fast;
		case AR_CODE:
			return &g_arrow_code_line;
		case AR_DEL:
			return &g_arrow_del;
		case AR_OP2:
			return &g_arrow_op2;
		case AR_ERROR:
			return &g_arrow_error;
		case AR_CHALLENGE:
			return &g_arrow_challenge;
		case AR_IB:
			return &g_arrow_ib;
		case AR_OB:
			return &g_arrow_ob;
		case AR_EXEC:
			return &g_arrow_exec;
		case AR_REG:
			return &g_arrow_regs;
		case AR_ZF:
			return &g_arrow_zf;
		case AR_IMM_UP:
			return &g_arrow_imm_up;
		default:
			return NULL;
	}
}
/* Function: ar_init_arrow
 * -----------------------------------------------------------------------------
 * Animates the arrow that points to the first instruction
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
void ar_init_arrow(int arrow_id)
{
	switch(arrow_id){
		case AR_INS:
			initialize_ins_arrow();
			break;
		case AR_INS_MINUS:
			initialize_ins_minus_arrow();
			break;
		case AR_DROP:
			initialize_drop_arrow();
			break;
		case AR_PLAY:
			initialize_play_arrow();
			break;
		case AR_STEP:
			initialize_step_arrow();
			break;
		case AR_FAST:
			initialize_fast_arrow();
			break;
		case AR_CODE:
			initialize_code_line_arrow();
			break;
		case AR_DEL:
			initialize_del_arrow();
			break;
		case AR_OP2:
			initialize_op2_arrow();
			break;
		case AR_ERROR:
			initialize_error_arrow();
			break;
		case AR_CHALLENGE:
			initialize_challenge_arrow();
			break;
		case AR_IB:
			initialize_ib_arrow();
			break;
		case AR_OB:
			initialize_ob_arrow();
			break;
		case AR_EXEC:
			ar_reset_execution_arrow();
			break;
		case AR_REG:
			initialize_regs_arrow();
			break;
		case AR_ZF:
			initialize_zf_arrow();
			break;
		case AR_IMM_UP:
			initialize_imm_up_arrow();
			break;

		default:
			break;
	}
	arrow_t *arrow = get_arrow_by_id(arrow_id);
	if (arrow != NULL) {
		arrow->arrow_id = arrow_id;
		arrow->motion_initialized = false;
		dw_pulse_reset(&arrow->motion_pulse);
	}
}

/* Function: display_arrow
 * -----------------------------------------------------------------------------
 * Animates the arrow that points to the first instruction
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 */
void ar_display_arrow(int arrow_id, float animation_limit)
{
	arrow_t *aptr = get_arrow_by_id(arrow_id);
	if (aptr != NULL && aptr->visible == true){
		if (arrow_id == AR_REG) {
			SDL_Rect heading = rg_get_heading_bounds();
			aptr->box.x = heading.x + heading.w/2 - aptr->box.w/2;
		} else if (arrow_id == AR_IMM_UP) {
			SDL_Rect heading = im_get_label_bounds();
			aptr->box.x = heading.x + heading.w/2 - aptr->box.w/2;
		} else if (arrow_id == AR_EXEC &&
		           cp_count(cw_get_code_program()) > 0) {
			int arrow_y =
				cw_get_instruction_y_coord(0) + aptr->code_offset_y;
			SDL_Rect viewport = cw_get_visible_code_rect();
			int64_t arrow_center = (int64_t)arrow_y + aptr->box.h / 2;
			int64_t viewport_bottom =
				(int64_t)viewport.y + viewport.h;
			if (viewport.h <= 0 || arrow_center < viewport.y ||
			    arrow_center >= viewport_bottom) {
				return;
			}
			aptr->box.y = arrow_y;
		}
		animate_arrow(aptr, animation_limit);
	}
}


/* Function: ar_animate_arrow
 * -----------------------------------------------------------------------------
 * Animates the movement of an arrow object in a given direction
 *
 * Arguments:
 *	x: starting x position.
 *	y: starting y position.
 *	arrow: arrow object that will be animated
 *  dir: direction of the movement of the arrow
 *  travel: how long the animation will move on the screen
 *
 * Return:
 *	Void.
 */
static void animate_arrow(arrow_t *arrow, float animation_limit)
{
	assert(arrow != NULL && "arrow object is NULL");
	float progress;
	if (!get_arrow_animation_progress(arrow, animation_limit, &progress)) {
		arrow->box.x = arrow->startx;
		arrow->box.y = arrow->starty;
		return;
	}
	if (arrow->travel > 0 || arrow_has_highlight_provider(arrow->arrow_id)) {
		position_arrow(arrow, progress);
	}
	draw_arrow(arrow);
}

static bool get_arrow_animation_progress(arrow_t *arrow,
										 float animation_limit,
										 float *progress)
{
	if (arrow == NULL || progress == NULL || arrow->arrow_id < 0 ||
	    arrow->arrow_id >= ARROW_ID_COUNT) {
		return false;
	}

	if (get_highlight_progress(arrow, progress, animation_limit)) {
		if (!arrow_uses_shared_highlight_phase(arrow->arrow_id) &&
		    arrow->highlight_progress_inverted) {
			*progress = 1.0f - *progress;
		}
		return true;
	}

	if (arrow_uses_shared_highlight_phase(arrow->arrow_id)) {
		/* Progress 1 places the downward arrow nearest the Play control. */
		*progress = ha_get_progress();
		return true;
	}

	if (arrow_has_highlight_provider(arrow->arrow_id)) {
		return false;
	}

	*progress = arrow->travel > 0 ?
		get_private_motion_progress(arrow, animation_limit) : 0.0f;
	return true;
}

static bool arrow_uses_shared_highlight_phase(int arrow_id)
{
	return arrow_id == AR_PLAY;
}

static bool get_highlight_progress(const arrow_t *arrow, float *progress,
								  float animation_limit)
{
	if (arrow == NULL || progress == NULL) {
		return false;
	}
	if (arrow->arrow_id < 0 || arrow->arrow_id >= ARROW_ID_COUNT) {
		return false;
	}
	bool available = false;
	switch (g_arrow_highlight_targets[arrow->arrow_id]) {
	case HIGHLIGHT_INSTRUCTION:
		available = iw_get_highlight_instruction_progress(progress);
		break;
	case HIGHLIGHT_CODE_BOX:
		available = cw_get_code_box_highlight_progress(progress,
		                                               animation_limit);
		break;
	case HIGHLIGHT_CHALLENGE:
		available = cw_get_challenge_highlight_progress(progress,
		                                               animation_limit);
		break;
	case HIGHLIGHT_INPUT_BUFFER:
		available = bf_get_input_buffer_highlight_progress(progress,
		                                                  animation_limit);
		break;
	case HIGHLIGHT_OUTPUT_BUFFER:
		available = bf_get_output_buffer_highlight_progress(progress,
		                                                   animation_limit);
		break;
	case HIGHLIGHT_REGISTERS:
		available = rg_get_register_highlight_progress(progress,
		                                              animation_limit);
		break;
	case HIGHLIGHT_STEP:
		available = get_stage_button_highlight_progress(STEP, progress,
		                                               animation_limit);
		break;
	case HIGHLIGHT_FAST:
		available = get_stage_button_highlight_progress(FAST, progress,
		                                               animation_limit);
		break;
	case HIGHLIGHT_IMMEDIATES:
		available = im_get_highlight_progress(progress, animation_limit);
		break;
	case HIGHLIGHT_ZERO_FLAG:
		available = rg_get_zero_flag_highlight_progress(progress,
		                                              animation_limit);
		break;
	case HIGHLIGHT_NONE:
		break;
	}
	if (!available) {
		return false;
	}
	if (!isfinite(*progress)) {
		*progress = 0.0f;
	} else if (*progress < 0.0f) {
		*progress = 0.0f;
	} else if (*progress > 1.0f) {
		*progress = 1.0f;
	}
	return true;
}

static bool arrow_has_highlight_provider(int arrow_id)
{
	return arrow_id >= 0 && arrow_id < ARROW_ID_COUNT &&
	       g_arrow_highlight_targets[arrow_id] != HIGHLIGHT_NONE;
}

static bool get_stage_button_highlight_progress(int button_id,
												float *progress,
												float animation_limit)
{
	return sb_get_button_highlight_progress(button_id, progress,
	                                        animation_limit);
}

static void initialize_motion_pulse(arrow_t *arrow, float animation_limit)
{
	int offset = 0;
	switch (arrow->dir) {
		case AR_UP:
			offset = arrow->starty - arrow->box.y;
			break;
		case AR_DOWN:
			offset = arrow->box.y - arrow->starty;
			break;
		case AR_RIGHT:
			offset = arrow->box.x - arrow->startx;
			break;
		case AR_LEFT:
			offset = arrow->progress_from_positive_side ?
			    arrow->travel - (arrow->box.x - arrow->startx) :
			    arrow->startx - arrow->box.x;
			break;
		default:
			break;
	}

	if (offset < 0) {
		offset = 0;
	} else if (offset > arrow->travel) {
		offset = arrow->travel;
	}
	arrow->motion_pulse.value = dw_pulse_progress((float)offset,
	                                             (float)arrow->travel)
	                            * animation_limit;
	arrow->motion_pulse.descending = arrow->progress_from_positive_side ?
	    !arrow->in_place : arrow->in_place;
	arrow->motion_initialized = true;
}

static float get_private_motion_progress(arrow_t *arrow,
										 float animation_limit)
{
	if (!arrow->motion_initialized) {
		initialize_motion_pulse(arrow, animation_limit);
	}
	float progress = dw_pulse_value(&arrow->motion_pulse, animation_limit);
	dw_pulse_advance(&arrow->motion_pulse, animation_limit);
	return dw_pulse_progress(progress, animation_limit);
}

static void position_arrow(arrow_t *arrow, float progress)
{
	if (!isfinite(progress) || progress < 0.0f) {
		progress = 0.0f;
	} else if (progress > 1.0f) {
		progress = 1.0f;
	}
	int distance = (int)(arrow->travel * progress);
	switch (arrow->dir) {
		case AR_UP:
			arrow->box.y = arrow->starty - distance;
			break;
		case AR_DOWN:
			arrow->box.y = arrow->starty + distance;
			break;
		case AR_RIGHT:
			arrow->box.x = arrow->startx + distance;
			break;
		case AR_LEFT:
			arrow->box.x = arrow->progress_from_positive_side ?
			    arrow->startx + arrow->travel - distance :
			    arrow->startx - distance;
			break;
		default:
			break;
	}
}

static void draw_arrow(arrow_t *arrow)
{
	switch (arrow->dir) {
		case AR_UP:
			dw_draw_rotated_texture_fits_h(arrow->box.x, arrow->box.y,
			                              arrow->box.h, -90.0, arrow->texture);
			break;
		case AR_DOWN:
			dw_draw_rotated_texture_fits_h(arrow->box.x, arrow->box.y,
			                              arrow->box.h, 90.0, arrow->texture);
			break;
		case AR_RIGHT:
			dw_draw_rotated_texture_fits_h(arrow->box.x, arrow->box.y,
			                              arrow->box.h, 0.0, arrow->texture);
			break;
		case AR_LEFT:
			dw_draw_rotated_texture_fits_h(arrow->box.x, arrow->box.y,
			                              arrow->box.h, 180.0, arrow->texture);
			break;
		default:
			break;
	}
}

