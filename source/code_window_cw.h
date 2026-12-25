#ifndef CODE_WINDOW_CW_H
#define CODE_WINDOW_CW_H

#include <SDL.h>
#include "code_line_cl.h"
#include "code_program_cp.h"
#include "code_edit_ce.h"

#define CW_EMPTY 0
#define MAX_CODE_LINES 99

/* Temporary compatibility surface; migrate callers in Stage 10 and remove
 * only unused wrappers during Stage 11. */

enum operand_positions{
	FIRST_OP,
	SECOND_OP
};

enum code_line_element{
	CW_INS,
	CW_OP1,
	CW_OP2,
	CW_LABEL
};

void cw_draw_code_window(void);
void cw_create_code_list(void);
void cw_set_scroll_box(SDL_Rect r);
void cw_set_code_box(SDL_Rect r);
void cw_set_challenge_text(const char *text);
bool cw_set_challenge_level(int level_id);
void cw_set_challenge_highlight(bool enabled);
void cw_set_code_box_highlight(bool enabled);
void cw_set_stage_name(char *text);
void cw_player_holding_instruction(code_line_t *line, bool arng, bool del);
bool cw_chk_click_code(void);
bool cw_chk_rclick_code(void);

code_line_t *cw_get_clicked_code(void);
code_line_t *cw_get_rclicked_code(void);
ce_result_t cw_clone_rclicked_line(code_line_t *line, code_line_t **clone);

bool cw_check_code_sorted(void);
void cw_sort_code(void);
code_line_t *cw_get_code_line_pending_operand(void);
bool cw_chk_click_code_op(void);
bool cw_chk_click_code_op2(int code_line_pos);

void cw_change_clicked_code_line_state(void);
void cw_cancel_pending_operand_change(void);
void cw_reset_code_execution(void);
void cw_add_saved_line(char *line);
void cw_destroy_code_window_assets(void);
void cw_destroy_renderer_assets(void);
int cw_get_instruction_y_coord(int instruction_position); //review usage
void cw_update_saved_jump_instructions(void);
SDL_Rect cw_get_text_box_rect(void);
float cw_get_challenge_highlight_limit(void);
bool cw_get_code_box_highlight_progress(float *progress,
										float animation_limit);
bool cw_get_challenge_highlight_progress(float *progress,
										float animation_limit);
void cw_init_code_window_texture(void);
SDL_Rect cw_get_code_line_coord_at_pos(int code_line_element, int pos);
/* Returns the full instruction-button rectangle for the current append slot
 * in logical canvas coordinates. Uses current committed code/scroll layout;
 * false leaves out_rect unchanged if unavailable, uninitialized, at capacity,
 * or out_rect is NULL. Does not mutate code-window state.
 */
bool cw_get_append_insertion_slot_rect(SDL_Rect *out_rect);
/* Returns a borrowed held label on success; failure retains no candidate assets.
 * Temporary stage/controller adapter, retired with Stage 10/11 edit migration. */
code_line_t *cw_create_automatic_jump_label(code_line_t *jump);
void cw_clear_code_list(void);
void cw_assign_op_to_line(operand_t *op, code_line_t *line);
/* Consumes op on success or failure. On incompatibility, diagnostic describes
 * the rejected candidate while the pending edit session is retained. */
ce_result_t cw_assign_op_to_line_with_diagnostic(
	operand_t *op, code_line_t *line, ce_diagnostic_t *diagnostic);
void cw_highlight_code_pending_operand(void);
SDL_Rect cw_get_stage_code_box(void);
/* Returns the visible code viewport in logical-canvas coordinates, inset by
 * the code frame border. Returns an empty rectangle when the viewport is
 * unavailable. Does not mutate code-window state or allocate.
 */
SDL_Rect cw_get_visible_code_rect(void);
/* Requests an eased reveal of target.y/target.h in the visible code viewport;
 * target is in logical-canvas coordinates and x/w are ignored. Positive
 * pending deltas move content down. Clamps existing pending scroll to keep the
 * target visible. Returns true when already revealed or layout is unavailable;
 * false means reveal is still needed. Does not allocate or mutate the program.
 */
bool cw_scroll_to_reveal(SDL_Rect target);
/* Borrowed model view; callers must not mutate program ordering or ownership. */
const code_program_t *cw_get_code_program(void);
#endif
