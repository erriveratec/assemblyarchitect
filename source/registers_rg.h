#ifndef REGISTERS_RG_H
#define REGISTERS_RG_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "list.h"
#include "code_line_cl.h"
#include "ui/value_box_vb.h"
#include "gameplay/ui_highlight_source.h"

typedef struct reg_t{
	btn_t *b;
	int id;
	vb_value_box_t value;
} reg_t;


void create_register_list(void);
void rg_set_register_box(SDL_Rect r);
void rg_add_register_to_list(int id);
void rg_draw_registers(float animation_limit);
void rg_set_register_highlight_source(ui_highlight_source_t source,
									  bool enabled);
bool rg_get_register_highlight_progress(float *progress,
										float animation_limit);
void rg_set_zero_flag_highlight_source(ui_highlight_source_t source,
									  bool enabled);
bool rg_get_zero_flag_highlight_progress(float *progress,
										float animation_limit);
void rg_draw_flag_boxes(float animation_limit);
bool rg_chk_rel_in_reg(void);
operand_t *rg_get_default_operand_register(void);
operand_t *rg_create_sel_reg_op(void);
operand_t *rg_create_register_operand_by_id(int id);
int rg_get_register_value_box_x_coord_by_id(int id);
int rg_get_register_value_box_y_coord_by_id(int id);
vb_value_box_t rg_get_register_value_box_by_id(int id);
void rg_set_register_value_box(int id, vb_value_box_t val);
void rg_reset_register_values(void);
void rg_destroy_register_list(void);
void rg_update_register_box_position(void);
void rg_init_flag_and_vboxes(void);
int rg_get_ibox_x(void);
int rg_get_ibox_y(void);
int rg_get_obox_y(void);
vb_value_box_t rg_get_ibox_value_box(void);
vb_value_box_t rg_get_obox_value_box(void);
void rg_set_ibox_value_box(vb_value_box_t value);
void rg_set_obox_value_box(vb_value_box_t value);
void rg_reset_ibox(void);
void rg_reset_obox(void);
void rg_reset_rflags(void);
void rg_destroy_value_boxes(void);
bool rg_init_reg_texture(void);
bool rg_refresh_heading(void);
void rg_destroy_reg_texture(void);
SDL_Rect rg_get_register_box(void);
SDL_Rect rg_get_heading_bounds(void);
SDL_Rect rg_get_panel_size(void);
SDL_Rect rg_get_initial_input_value_box_bounds(void);
SDL_Rect rg_get_input_value_box_bounds(void);
SDL_Rect rg_get_output_value_box_bounds(void);
SDL_Rect rg_get_zero_flag_bounds(void);
int rg_get_panel_value_offset(void);
List *rg_get_register_list(void);
int rg_get_reg_box_y_pos(int pos);
vb_value_box_t rg_get_flag_value_box_by_id(int id);
void rg_set_flag_value_box(int id, vb_value_box_t val);
#endif
