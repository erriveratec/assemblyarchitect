#include "instruction_window_iw.h"

#include <assert.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <SDL.h>
#include "list.h"
#include "ui/button_bt.h"
#include "code_line_cl.h"
#include "code_layout_cly.h"
#include "dbg.h"
#include "dimensions_dm.h"
#include "stage_buttons_sb.h"
#include "aux.h"
#include "gameplay/highlight_animation_ha.h"
#include "code_window_cw.h"
#include "ui/ui_metrics_um.h"
#include "instruction_layout_il.h"
#include "ui/typography_ty.h"
#include "localization_l10n.h"


texture_t *instructions_text;

static List *instruction_list = NULL;
SDL_Rect g_instruction_box;
static int g_highlight_instruction_mask;
static float g_instruction_highlight_value;
static uint64_t g_instruction_heading_revision;
static uint64_t g_instruction_heading_failed_revision;
static bool g_instruction_heading_initialized;

static List *get_instruction_list(void);
static void draw_instruction_text(void);
static void draw_highlighted_instruction(btn_t *button);
static bool refresh_instruction_heading(bool retry_failed_revision);
static texture_t *create_instruction_heading(void);

/* Function: iw_init_ins_box
 *------------------------------------------------------------------------------
 * Creates the instructions texture of the instruction box
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
bool iw_init_ins_box(void)
{
	if (g_instruction_heading_initialized) {
		return refresh_instruction_heading(true);
	}
	if (!refresh_instruction_heading(true)) {
		return false;
	}
	g_instruction_box = il_get_initial_instruction_bounds();
	g_instruction_heading_initialized = true;
	return true;
}

bool iw_refresh_heading(void)
{
	return g_instruction_heading_initialized &&
	       refresh_instruction_heading(false);
}

void iw_destroy_ins_box(void)
{
	dw_free_texture(instructions_text);
	instructions_text = NULL;
	g_instruction_heading_initialized = false;
	g_instruction_heading_revision = 0;
	g_instruction_heading_failed_revision = 0;
}

SDL_Rect iw_get_heading_bounds(void)
{
	SDL_Rect bounds = {0};
	if (g_instruction_heading_initialized) {
		(void)iw_refresh_heading();
	}
	if (instructions_text == NULL || instructions_text->w <= 0 ||
	    instructions_text->h <= 0) {
		return bounds;
	}
	SDL_Rect instruction_bounds = il_get_initial_instruction_bounds();
	int height = ty_stage_label_height();
	if (height <= 0) {
		return bounds;
	}
	int width = ax_get_texture_w_fit_h(height, instructions_text);
	if (width > instruction_bounds.w) {
		height = instruction_bounds.w * height / width;
		if (height <= 0) {
			return bounds;
		}
		width = ax_get_texture_w_fit_h(height, instructions_text);
	}
	bounds = (SDL_Rect){
		.x = instruction_bounds.x,
		.y = instruction_bounds.y - height,
		.w = width,
		.h = height
	};
	return bounds;
}

static texture_t *create_instruction_heading(void)
{
	l10n_result_t heading = l10n_lookup_key_for_language(
		l10n_current_language(), L10N_KEY_PANEL_INSTRUCTIONS_HEADING);
	if ((heading.status != L10N_OK && heading.status != L10N_FALLBACK) ||
	    heading.text == NULL || heading.text[0] == '\0') {
		fprintf(stderr, "Instruction heading localization lookup failed\n");
		return NULL;
	}
	texture_t *texture = dw_create_text_tex(heading.text, C_AMBER);
	if (texture == NULL || texture->w <= 0 || texture->h <= 0) {
		dw_free_texture(texture);
		fprintf(stderr, "Instruction heading texture creation failed\n");
		return NULL;
	}
	return texture;
}

static bool refresh_instruction_heading(bool retry_failed_revision)
{
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		fprintf(stderr, "Instruction heading requires initialized localization\n");
		return false;
	}
	if (revision == g_instruction_heading_revision &&
	    instructions_text != NULL) {
		return true;
	}
	if (!retry_failed_revision &&
	    revision == g_instruction_heading_failed_revision) {
		return false;
	}
	g_instruction_heading_failed_revision = revision;
	texture_t *replacement = create_instruction_heading();
	if (replacement == NULL) {
		return false;
	}
	texture_t *previous = instructions_text;
	instructions_text = replacement;
	g_instruction_heading_revision = revision;
	g_instruction_heading_failed_revision = 0;
	dw_free_texture(previous);
	return true;
}

/* Function: iw_get_instruction_box_by_pos
 *------------------------------------------------------------------------------
 * Returns the box coordinates of an instruction of a given pos
 *
 * Arguments:
 *	pos: The position of the instruction on the instruction list
 *
 * Return:
 *	Lower y value of the instruction
 */
SDL_Rect iw_get_instruction_rect_by_pos(int pos)
{
	int list_size = iw_get_instruction_list_size();
	assert(pos >= 0 && pos < list_size && "Incorrect position");
	
	List *instructions = get_instruction_list();
	instruction_t *i;
	int count = 0;

	LIST_FOREACH(instructions, first, next, cur){ 
		i = cur->value;
		if (count == pos){
			break;
	   	}
		count++;
   }
   assert(i != NULL && "null pointer returned for instruction");
   return i->b->r;
}


/* Function: iw_get_instruction_y_by_id
 *------------------------------------------------------------------------------
 * This function returns THE LOWER y value of an instruction
 *
 * Arguments:
 *	id: the id of the instruction 
 *
 * Return:
 *	Lower y value of the instruction
 */
int iw_get_instruction_y_by_id(int id)
{
	assert(id > INSTRUCTION_MIN && id < INSTRUCTION_MAX && "Invalid id");

	List *instructions = get_instruction_list();

	instruction_t *i;
	LIST_FOREACH(instructions, first, next, cur){ 
		i = cur->value;
		if (id == i->id){
			break;
	   	}
   }
   assert(i != NULL && "null pointer returned for instruction");
   return i->b->r.y + i->b->r.h;
}

/* Function: draw_instruction_text
 *------------------------------------------------------------------------------
 * Drasw the instruction text that is above the instruction box.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static void draw_instruction_text(void)
{
	SDL_Rect bounds = iw_get_heading_bounds();
	if (bounds.w > 0 && bounds.h > 0) {
		dw_draw_texture_fit_h(bounds, instructions_text);
	}
}

/* Function: iw_get_instruction_list_size
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	int: size of the instruction list
 */
int iw_get_instruction_list_size(void)
{
	assert(instruction_list != NULL);
	List *instructions = get_instruction_list();
	int instruction_count = List_count(instructions);
	return instruction_count;
}

/* Function: iw_create_instruction_list
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 *
 */
void iw_create_instruction_list(void)
{
	assert(instruction_list == NULL && "The register list is not NULL");
	instruction_list = List_create();
	return;
}

/* Function: iw_destroy_instruction_list
 *------------------------------------------------------------------------------
 * Destroys the instruction list when leaving a level.
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 *
 */
void iw_destroy_instruction_list(void)
{
	List *instructions = get_instruction_list();
	if (instructions == NULL) {
		return;
	}
	LIST_FOREACH(instructions, first, next, cur){ 
	   
		instruction_t *c = cur->value;
	  	bt_destroy_button(c->b);
	  	free(c);
   	}
	List_destroy(instruction_list);
	instruction_list = NULL;
}
/* Function: get_instruction_list
 *------------------------------------------------------------------------------
 * This function returns the pointer to the instruction list.
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 *
 */
static List *get_instruction_list(void)
{
	return instruction_list;
}



/* Function: iw_chk_click_ins
*------------------------------------------------------------------------------
* This functions verifies if the user clicked one of the instructions available
* in the screen
*
* Arguments:
* 	instructions: the list of instructions.
*	
* Return:
*	true if the user clicked over an instructions, false if otherwise
*
*/

bool iw_chk_click_ins(void)
{
	List *instructions = get_instruction_list();
   	bool clicked = false;

	if (sb_chk_rst_esc_menu_active() == false){
		LIST_FOREACH(instructions, first, next, cur){ 
		   
		   instruction_t *c = cur->value;
		   
		   if (bt_btn_clicked(c->b) == true){
			   clicked = true;
			   break;
		   } 
   		}	
	}
   
   return clicked;
}

/* Function: iw_get_clicked_instruction
 *------------------------------------------------------------------------------
 * This function returns the pointer of the selected instruction
 *
 * Arguments:
 * 	None.
 *	
 * Return:
 *	the pointer to the specific instruction that has been clicked.
 *	NULL if not button was clicked
 *
 */
instruction_t *iw_get_clicked_instruction(void)
{
	List *instructions = get_instruction_list();
	assert(NULL != instructions && "The instruction pointer cannot be NULL");
	LIST_FOREACH(instructions, first, next, cur){ 
		
		instruction_t *c = cur->value;
		if (true == bt_btn_clicked(c->b)){
			return c;
		} 
	}
	return NULL;
}

/* Function: iw_add_instruction_to_list
 *-----------------------------------------------------------------------------
 * This function simplifies the construction of the list of instructions that
 * will be available to the player in a given stage. This function assigns the
 * adecuate and corresponding coordinates based on the position of the 
 * instruction box.
 *
 * Arguments:
 * 	id: The id of the instruction that will be added to the list.
 *	
 * Return:
 *	void
 *
 */
void iw_add_instruction_to_list(int id)
{
	List *instructions = get_instruction_list();

	assert(NULL != instructions && "Instruction pointer is NULL");
	
	char *text = cl_get_instruction_text(id);
	texture_t *instruction_text = dw_create_text_tex(text, 
								  C_WHITE);
	
	int list_size = List_count(instructions);
	
	SDL_Rect ib = il_get_initial_instruction_bounds();
	
	int x = ib.x + um_padding_horizontal_with_border()+ um_padding_horizontal();
	int y;
	int line_spacing = cly_code_line_spacing(
		cl_get_code_button_size().h, um_padding_vertical());
	if (list_size == 0){
		 y = ib.y + um_padding_vertical_with_border() + um_padding_vertical();
	} else {
		y = ib.y + um_padding_vertical_with_border()+ um_padding_vertical()
		    + list_size*line_spacing;
	}
	SDL_Rect r = cl_get_code_button_size();
	
	r.x = x;
	r.y = y;
	btn_t *b = bt_create_btn(r, instruction_text);
	check_mem(b);

	instruction_t *new_ins = cl_create_instruction(id, b);

	List_push(instructions, new_ins);
error:
	return;
}

/* Function: iw_update_ins_box_size
 * -----------------------------------------------------------------------------
 * Updates the size of the instruction box according to the number of
 * instructions available to the player
 *
 * Arguments:
 *	Void.
 *	
 * Return:
 *	void
 *
 */
void iw_update_ins_box_size(void)
{
 	int size = iw_get_instruction_list_size();

	g_instruction_box.h = il_get_initial_instruction_bounds().h;
	if (size > 4){
		int increase_factor = size - 4;
		int line_spacing = cly_code_line_spacing(
			cl_get_code_button_size().h, um_padding_vertical());
		g_instruction_box.h += increase_factor*line_spacing;
	}
}

/* Function: iw_draw_ins_box
 * -----------------------------------------------------------------------------
 * This function displays the instructions available for a level.
 *
 * Arguments:
 *	Void.
 *	
 * Return:
 *	void
 *
 */
void iw_draw_ins_box(void)
{
	List *instructions = get_instruction_list();
	assert(instructions != NULL && "Invalid pointer");
	(void)iw_refresh_heading();

	draw_instruction_text();
	
	dw_draw_thick_rect(g_instruction_box, um_border_width(), C_GREY);
	float anim_limit = cw_get_challenge_highlight_limit();
	g_instruction_highlight_value = g_highlight_instruction_mask != 0 ?
	    ha_get_value(anim_limit) : 0.0f;

	LIST_FOREACH(instructions, first, next, cur){
		instruction_t *c = cur->value;
		if ((g_highlight_instruction_mask & (1 << c->id)) != 0) {
			draw_highlighted_instruction(c->b);
		} else {
			bt_draw_btn(c->b, sb_chk_rst_esc_menu_active(), false);
		}
	}
}

void iw_set_highlight_instructions(int instruction_mask)
{
	g_highlight_instruction_mask = instruction_mask;
}

bool iw_get_highlight_instruction_progress(float *progress)
{
	if (progress == NULL || g_highlight_instruction_mask == 0) {
		return false;
	}
	float anim_limit = cw_get_challenge_highlight_limit();
	if (!isfinite(anim_limit) || anim_limit <= 0.0f) {
		return false;
	}
	*progress = ha_get_progress();
	return true;
}

static void draw_highlighted_instruction(btn_t *button)
{
	float cycle_pulse = g_instruction_highlight_value;
	float center_x = button->r.x + button->r.w / 2.0f;
	float center_y = button->r.y + button->r.h / 2.0f;
	float fit_scale = (float)button->r.w / button->t->w;
	float fit_height = (float)button->r.h / button->t->h;
	fit_scale = fit_scale < fit_height ? fit_scale : fit_height;
	SDL_FRect base_text = {
		.x = center_x - button->t->w * fit_scale / 2.0f,
		.y = center_y - button->t->h * fit_scale / 2.0f,
		.w = button->t->w * fit_scale,
		.h = button->t->h * fit_scale
	};
	SDL_FRect text = dw_grow_rect_height(
	    base_text, cycle_pulse * DW_TEXT_HIGHLIGHT_GROWTH_FACTOR);
	dw_set_texture_color_mod(button->t, C_WHITE);
	dw_draw_texture_fit_h_f(text, button->t);
	dw_set_texture_color_mod(button->t, C_WHITE);
}


