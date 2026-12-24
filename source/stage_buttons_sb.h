#ifndef STAGE_BUTTONS_SB_H
#define STAGE_BUTTONS_SB_H

#include <stdlib.h>
#include <stdio.h>
#include "draw_dw.h"
#include "gameplay/ui_highlight_source.h"

enum stage_buttons_e {
	INVALID,
	STOP,
	STEP,
	PLAY,
	FAST
};

extern texture_t *stop_button;
extern texture_t *fast_button;
extern texture_t *play_button;
extern texture_t *step_forward_button;
extern texture_t *return_button;
extern texture_t *reset_button;
extern texture_t *tutorial_review_button;


void sb_draw_ret_btn(void);
void sb_init_ret_btn(void);

void sb_init_stage_btns(void);
void sb_draw_stage_btns(int code_size, float animation_limit);
void sb_handle_screen_resize(void);
void sb_set_highlight_source(ui_highlight_source_t source,
							int button_id,
							bool enabled);
bool sb_get_button_highlight_progress(int button_id,
									  float *progress,
									  float animation_limit);
bool sb_chk_click_stage_btn(void);
int identify_clicked_stage_button(void);
bool sb_chck_rel_ret_btn(void);
SDL_Rect sb_get_stage_btns(void);

int sb_get_play_button_member(int member);
SDL_Rect sb_get_sb_rect(int member);


void sb_set_step_btns_avail(bool state);
bool sb_are_step_btns_avail(void);

void sb_draw_rst_btn(void);
void sb_init_rst_btn(void);
void sb_draw_hover_labels(void);
void sb_set_tutorial_review_btn_state(bool visible, bool blocked);
void sb_draw_tutorial_review_btn(void);
bool sb_chk_rel_tutorial_btn(void);
/* Releases the tutorial-review button and cached stage-button labels. */
void sb_destroy_tutorial_review_btn(void);

bool sb_chk_rel_rst_btn(void);

bool sb_chk_rst_esc_menu_active(void);
/* Set by the stage each frame while a stage modal owns input; it suppresses
 * hover, hover sounds and tooltips without changing release checks. */
void sb_set_modal_input_blocked(bool blocked);
bool sb_chk_hov_rst_ret_btns(void);

#endif
