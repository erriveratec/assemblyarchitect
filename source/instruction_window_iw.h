#ifndef INSTRUCTION_WINDOW_IW_H
#define INSTRUCTION_WINDOW_IW_H

#include "code_line_cl.h"


void iw_create_instruction_list(void);
void iw_destroy_instruction_list(void);
void iw_add_instruction_to_list(int id);
bool iw_chk_click_ins(void);
instruction_t *iw_get_clicked_instruction(void);
void iw_draw_ins_box(void);
void iw_set_highlight_instructions(int instruction_mask);
bool iw_get_highlight_instruction_progress(float *progress);
int iw_get_instruction_y_by_id(int id);
int iw_get_instruction_list_size(void);
SDL_Rect iw_get_instruction_rect_by_pos(int pos);
bool iw_init_ins_box(void);
bool iw_refresh_heading(void);
void iw_destroy_ins_box(void);
SDL_Rect iw_get_heading_bounds(void);
void iw_update_ins_box_size(void);
#endif
