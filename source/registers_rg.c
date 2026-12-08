#include "registers_rg.h"

#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include <assert.h>
#include <stdbool.h>
#include <math.h>
#include "dbg.h"
#include "draw_dw.h"
#include "gameplay/highlight_animation_ha.h"
#include "aux.h"
#include "code_line_cl.h"
#include "code_window_cw.h"
#include "dimensions_dm.h"
#include "stage_buttons_sb.h"
#include "ui/ui_metrics_um.h"
#include "ui/typography_ty.h"
#include "localization_l10n.h"

#define DEFAULT_OPERAND RAX
#define RG_HIGHLIGHT_REGISTER_VALUES 0

#define ZF_TEXT "ZF"

static const int REGISTER_PANEL_WIDTH = 250;
static const int REGISTER_PANEL_HEIGHT = 400;
static const int REGISTER_PANEL_VALUE_OFFSET = 25;
static const int REGISTER_SPACING = 5;
static const int ZERO_FLAG_OFFSET = 10;



static List *register_list = NULL;
static SDL_Rect register_box;
static bool g_register_highlight;
static unsigned int g_register_highlight_sources;
static float g_register_highlight_value;
static unsigned int g_zero_flag_highlight_sources;
static bool g_zero_flag_highlight;

static void set_register_box_member(int value, int member);
reg_t *create_register(int id, btn_t *b);
static SDL_Rect get_register_hit_rect(const reg_t *reg);
static reg_t *find_released_register(void);
static void destroy_register_list(void);
static void draw_register_text(void);
static void draw_register_box(void);
static void draw_value_boxes(void);
#if RG_HIGHLIGHT_REGISTER_VALUES
static SDL_FRect grow_register_rect(SDL_Rect rect, float height_growth);
#endif
static SDL_FRect get_highlighted_label_rect(SDL_Rect base_region,
											texture_t *texture,
											float pulse);
static void draw_text_label_highlight(texture_t *texture,
										 SDL_Rect base_region,
										 float pulse,
										 SDL_Color color);
#if RG_HIGHLIGHT_REGISTER_VALUES
static void draw_register_value_highlight(vb_value_box_t *value, btn_t *button);
static void draw_value_box_highlight(const vb_value_box_t *value,
									 SDL_FRect animated_box,
									 float pulse);
#endif
static void draw_register_button_highlight(btn_t *button);

vb_value_box_t g_ibox;
vb_value_box_t g_obox;

vb_value_box_t g_zf;

SDL_Rect rg_get_panel_size(void)
{
	SDL_Rect bounds = {
		.x = 0,
		.y = 0,
		.w = REGISTER_PANEL_WIDTH,
		.h = REGISTER_PANEL_HEIGHT
	};
	return bounds;
}

SDL_Rect rg_get_input_value_box_bounds(void)
{
	SDL_Rect value_size = vb_get_size();
	SDL_Rect panel = rg_get_register_box();
	SDL_Rect register_bounds = rg_get_register_box();
	SDL_Rect bounds = {
		.x = panel.x + panel.w - value_size.w - value_size.w / 5,
		.y = register_bounds.y - value_size.h - value_size.h / 4,
		.w = value_size.w,
		.h = value_size.h
	};
	return bounds;
}

SDL_Rect rg_get_initial_input_value_box_bounds(void)
{
	SDL_Rect code_box = cw_get_stage_code_box();
	SDL_Rect panel_size = rg_get_panel_size();
	SDL_Rect value_size = vb_get_size();
	SDL_Rect bounds = {
		.x = code_box.x + code_box.w + panel_size.w - value_size.w -
		     value_size.w / 5,
		.y = -value_size.h - value_size.h / 4,
		.w = value_size.w,
		.h = value_size.h
	};
	return bounds;
}

SDL_Rect rg_get_output_value_box_bounds(void)
{
	SDL_Rect value_size = vb_get_size();
	SDL_Rect panel = rg_get_register_box();
	SDL_Rect register_bounds = rg_get_register_box();
	SDL_Rect bounds = {
		.x = panel.x + panel.w - value_size.w - value_size.w / 5,
		.y = register_bounds.y + register_bounds.h + value_size.h / 4,
		.w = value_size.w,
		.h = value_size.h
	};
	return bounds;
}

SDL_Rect rg_get_zero_flag_bounds(void)
{
	SDL_Rect value_size = vb_get_size();
	SDL_Rect panel = rg_get_register_box();
	SDL_Rect bounds = {
		.x = panel.x + panel.w + ZERO_FLAG_OFFSET,
		.y = rg_get_reg_box_y_pos(0),
		.w = value_size.w,
		.h = value_size.h
	};
	return bounds;
}

int rg_get_panel_value_offset(void)
{
	return REGISTER_PANEL_VALUE_OFFSET;
}

static int rg_get_register_spacing(void)
{
	return REGISTER_SPACING;
}

texture_t *g_reg_text = NULL;
texture_t *g_zf_text = NULL;
static uint64_t g_reg_heading_revision;
static uint64_t g_reg_heading_failed_revision;


/* Function: iw_init_reg_texture
 *------------------------------------------------------------------------------
 * Creates the instructions texture of the instruction box
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static bool rg_refresh_heading_for_revision(bool retry_failed_revision)
{
	uint64_t revision = l10n_revision();
	if (revision == 0) {
		fprintf(stderr, "Register heading requires initialized localization\n");
		return false;
	}
	if (revision == g_reg_heading_revision && g_reg_text != NULL) {
		return true;
	}
	if (!retry_failed_revision &&
	    revision == g_reg_heading_failed_revision) {
		return false;
	}

	g_reg_heading_failed_revision = revision;
	l10n_result_t heading = l10n_lookup_key_for_language(
		l10n_current_language(), L10N_KEY_PANEL_REGISTERS_HEADING);
	if ((heading.status != L10N_OK && heading.status != L10N_FALLBACK) ||
	    heading.text == NULL || heading.text[0] == '\0') {
		fprintf(stderr, "Register heading localization lookup failed\n");
		return false;
	}
	texture_t *replacement = dw_create_text_tex(heading.text, C_AMBER);
	if (replacement == NULL || replacement->w <= 0 || replacement->h <= 0) {
		dw_free_texture(replacement);
		fprintf(stderr, "Register heading texture creation failed\n");
		return false;
	}

	texture_t *previous = g_reg_text;
	g_reg_text = replacement;
	g_reg_heading_revision = revision;
	g_reg_heading_failed_revision = 0;
	dw_free_texture(previous);
	return true;
}

bool rg_init_reg_texture(void)
{
	return rg_refresh_heading_for_revision(true);
}

bool rg_refresh_heading(void)
{
	if (g_reg_text == NULL) {
		return false;
	}
	return rg_refresh_heading_for_revision(false);
}

void rg_destroy_reg_texture(void)
{
	dw_free_texture(g_reg_text);
	g_reg_text = NULL;
	g_reg_heading_revision = 0;
	g_reg_heading_failed_revision = 0;
}

/* Function: rg_reset_ibox
 * -----------------------------------------------------------------------------
 * Assigns the value of the ibox to NO_VALUE
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_reset_ibox(void)
{
	g_ibox.value = NO_VALUE;
	dw_free_texture(g_ibox.t);
	g_ibox.t = NULL;
	g_ibox.t = dw_create_text_tex(ax_char_dash, C_WHITE);
}

/* Function: rg_reset_ibox
 * -----------------------------------------------------------------------------
 * Assigns the value of the ibox to NO_VALUE
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_reset_obox(void)
{
	g_obox.value = NO_VALUE;
	dw_free_texture(g_obox.t);
	g_obox.t = NULL;
	g_obox.t = dw_create_text_tex(ax_char_dash, C_WHITE);
}

/* Function: rg_set_ibox_value_box
 * -----------------------------------------------------------------------------
 * Sets the ibox value box
 *
 * Arguments:
 * 	The value box that will be set
 *	
 * Return:
 *	Void.
 *
 */
void rg_set_ibox_value_box(vb_value_box_t value)
{
	g_ibox.value = value.value;
	g_ibox.type = value.type;
	dw_free_texture(g_ibox.t);
	g_ibox.t = NULL;
	char *number = ax_number_to_string(g_ibox.value);
	g_ibox.t = dw_create_text_tex(number, C_WHITE);
	free(number);
	return;
}

/* Function: rg_set_obox_value_box
 * -----------------------------------------------------------------------------
 * Sets the obox value box
 *
 * Arguments:
 * 	The value box that will be set
 *	
 * Return:
 *	Void.
 *
 */
void rg_set_obox_value_box(vb_value_box_t value)
{
	g_obox.value = value.value;
	g_obox.type = value.type;
	dw_free_texture(g_obox.t);
	g_obox.t = NULL;
	char *number = ax_number_to_string(g_obox.value);
	g_obox.t = dw_create_text_tex(number, C_WHITE);
	free(number);
	return;
}
/* Function: rg_get_ibox_value_box
 * -----------------------------------------------------------------------------
 * Returns the ibox value box
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	ibox value box
 *
 */
vb_value_box_t rg_get_ibox_value_box(void)
{
	return g_ibox;
}

/* Function: rg_get_ibox_value_box
 * -----------------------------------------------------------------------------
 * Returns the ibox value box
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	ibox value box
 *
 */
vb_value_box_t rg_get_obox_value_box(void)
{
	return g_obox;
}

/* Function: rg_get_ibox_x
 * -----------------------------------------------------------------------------
 * Returns the x value of the value boxes
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	x_coordinate_of the value box
 *
 */
int rg_get_ibox_x(void)
{
	return g_ibox.box.x;
}

/* Function: rg_get_ibox_y
 * -----------------------------------------------------------------------------
 * Returns the y value of the ibox
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	y coordinate of the ibox
 *
 */
int rg_get_ibox_y(void)
{
	return g_ibox.box.y;

}
/* Function: rg_get_obox_y
 * -----------------------------------------------------------------------------
 * Returns the y value of the obox
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	y coordinate of the ibox
 *
 */
int rg_get_obox_y(void)
{
	return g_obox.box.y;

}

/* Function: rg_initialize_value_boxes
 * -----------------------------------------------------------------------------
 * The value boxes that will serve as an interface for handling values to 
 * the registers are initialized in this function
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_init_flag_and_vboxes(void)
{
	g_ibox.box = rg_get_input_value_box_bounds();
	g_ibox.value = NO_VALUE;
	g_ibox.visible_box = true;
	g_ibox.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	
	g_obox.box = rg_get_output_value_box_bounds();
	g_obox.value = NO_VALUE;
	g_obox.visible_box = true;
	g_obox.t = dw_create_text_tex(ax_char_dash, C_WHITE);

	g_zf.box = rg_get_zero_flag_bounds();
	g_zf.value = NO_VALUE;
	g_zf.visible_box = true;
	g_zf.t = dw_create_text_tex(ax_char_dash, C_GREY);
	g_zf_text = dw_create_text_tex(ZF_TEXT, C_WHITE);
	dw_set_texture_color_mod(g_zf_text, C_GREY);

	return;
}

/* Function: rg_destroy_value_boxes
 * -----------------------------------------------------------------------------
 * Destroy the value boxes for the level finished
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_destroy_value_boxes(void)
{
	dw_free_texture(g_ibox.t);
	dw_free_texture(g_obox.t);
	dw_free_texture(g_zf.t);
	dw_free_texture(g_zf_text);
	g_ibox.t = NULL;
	g_obox.t = NULL;
	g_zf.t = NULL;
	g_zf_text = NULL;
}

/* Function: draw_value_boxes
 * -----------------------------------------------------------------------------
 * Draws the register value boxes with white color
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
static void draw_value_boxes(void)
{
	vb_draw(&g_ibox, C_MAGENTA);
	vb_draw(&g_obox, C_CYAN);
	return;
}

/* Function: rg_draw_flag_boxes
 * -----------------------------------------------------------------------------
 * Draws the ZF value box and its label.
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_draw_flag_boxes(float animation_limit)
{
	vb_draw(&g_zf, C_GREY);
	SDL_Rect text = g_zf.box;
	text.h = cl_get_code_button_size().h;
	text.y += text.h;
	text.w = vb_get_size().w;
	if (g_zero_flag_highlight) {
		float pulse = ha_get_value(animation_limit);
		draw_text_label_highlight(g_zf_text, text, pulse, C_WHITE);
		dw_set_texture_color_mod(g_zf_text, C_GREY);
	} else {
		int width = ax_get_texture_w_fit_h(text.h, g_zf_text);
		text.x += (text.w - width) / 2;
		text.w = width;
		dw_draw_texture_fit_h(text, g_zf_text);
	}
	
	return;
}

/* Function: rg_get_reg_box_y_pos
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	pos: The position number of the register/used also for flags
 *	
 * Return:
 *	void
 *
 */
int rg_get_reg_box_y_pos(int pos)
{
	SDL_Rect cb = cl_get_code_button_size();
	int ofs = rg_get_panel_value_offset();
	int bet_reg = rg_get_register_spacing();
	int y = register_box.y + ofs + pos*2*(cb.h + bet_reg);

	return y;
}

/* Function: rg_update_register_box_position
 * -----------------------------------------------------------------------------
 * The final position of the register box will be calculated in the middle of
 * the screen when all the level registers are added. This function calculates
 * the final position that the register is going to have.
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_update_register_box_position(void)
{
	List *registers = rg_get_register_list();
	check_mem(registers);	

	int logical_height = dm_get_logical_height();

	int h = register_box.h;	
	int y = logical_height/2 - h/2;
	
	set_register_box_member(y, MEMBER_Y);

	SDL_Rect cb = cl_get_code_button_size();
	int i = 0;
	LIST_FOREACH(registers, first, next, cur){ 
		reg_t *c = cur->value;
		c->b->r.y = rg_get_reg_box_y_pos(i) + cb.h;
		c->value.box.y = rg_get_reg_box_y_pos(i);
		i++;
   	}

error:
	return;
}

/* Function: destroy_register_list
 *------------------------------------------------------------------------------
 * Destroys the register list and assigns a NULL value;
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	void.
 */
static void destroy_register_list(void)
{
	List_destroy(register_list);
	register_list = NULL;
}


/* Function: rg_destroy_register_list
 *------------------------------------------------------------------------------
 * Destroys the list of registers and assigns the value of the pointer to NULL.
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	void.
 */
void rg_destroy_register_list(void)
{
	List *registers = rg_get_register_list();
	if (registers == NULL) {
		return;
	}

	LIST_FOREACH(registers, first, next, cur){ 
		reg_t *c = cur->value;
		bt_destroy_button(c->b);
		dw_free_texture(c->value.t);
		free(c);
   	}
	destroy_register_list();
}

/* Function: rg_reset_register_values
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	void.
 */
void rg_reset_register_values(void)
{
	List *registers = rg_get_register_list();
	
	assert(registers != NULL && "Invalid pointer");
	
	LIST_FOREACH(registers, first, next, cur){
		reg_t *reg = cur->value;
		reg->value.value = NO_VALUE;
		dw_free_texture(reg->value.t);
   		reg->value.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	}

}

/* Function: rg_get_default_operand_register
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	Pointer to the object that will be assigned as a default reg operand.
 */
operand_t *rg_get_default_operand_register(void)
{
	operand_t *r = rg_create_register_operand_by_id(DEFAULT_OPERAND);
	return r;
}

/* Function: rg_get_register_list
 *------------------------------------------------------------------------------
 * This function returns the pointer to the register list.
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 *
 */
List *rg_get_register_list(void)
{
	return register_list;
}


/* Function: create_register_list
 *------------------------------------------------------------------------------
 * This function creates and initializes the register list.
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 *
 */
void create_register_list(void)
{
	assert(NULL == register_list && "The register list is not NULL");
	register_list = List_create();
	check_mem(register_list);

error:
	return;
}

/* Function: rg_get_register_box
 *------------------------------------------------------------------------------
 * Returns a copy of the current state of the register box
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Box of the member 
 *
 */
SDL_Rect rg_get_register_box(void)
{
	return register_box;
}

SDL_Rect rg_get_heading_bounds(void)
{
	SDL_Rect bounds = {0};
	if (g_reg_text != NULL) {
		(void)rg_refresh_heading();
	}
	int text_height = ty_stage_label_height();
	if (g_reg_text == NULL || text_height <= 0) {
		return bounds;
	}
	bounds.x = register_box.x;
	bounds.y = register_box.y - text_height;
	bounds.w = ax_get_texture_w_fit_h(text_height, g_reg_text);
	bounds.h = text_height;
	return bounds;
}


/* Function: set_register_box_member
 *------------------------------------------------------------------------------
 * This functions sets a specific member of the instruction_box
 *
 * Arguments:
 *	value: the value that will be set in a given member
 *	member: the member of the instruction box that will be set.
 *
 * Return:
 *	Void.
 *
 */
static void set_register_box_member(int value, int member)
{
	assert(member >= MEMBER_X && MEMBER_H >= member && "Invalid member");

	switch(member){
		case MEMBER_X:
			register_box.x = value;
			break;
		case MEMBER_Y:
			register_box.y = value;
			break;
		case MEMBER_W:
			register_box.w = value;
			break;
		case MEMBER_H:
			register_box.h = value;
			break;
	}
	return;
}

/* Function: create_operand
 * -----------------------------------------------------------------------------
 * This function creates a operand object.
 *
 * Arguments:
 * 	id: the id of the instruction that will be created.
 * 	b: the button object of the instruction.
 *
 * Return:
 *	Pointer to the created code node
 */
reg_t *create_register(int id, btn_t *b)
{
	assert(NULL != b && "The button pointer is NULL");
	assert(id > REG_MIN && id < REG_MAX && "Invalid operand id");
	
	reg_t *op = calloc(1, sizeof(*op));
	check_mem(op);

	SDL_Rect vb = vb_get_size();
	SDL_Rect cb = cl_get_code_button_size();
	op->b = b;
	op->id = id;
	op->value.box.x = b->r.x + (b->r.w - vb.w)/2;	
	op->value.box.y = b->r.y - cb.h;
	op->value.box.w = vb.w;
	op->value.box.h = vb.h;
	op->value.value = NO_VALUE;
	op->value.visible_box = true;
	op->value.t = dw_create_text_tex(ax_char_dash, C_WHITE);

error:
	return op;
}


/* Function: rg_create_reg_op_by_id
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	id: The id of the register operand that will be created.
 *	
 * Return:
 *	The operand of the created register
 *
 */
operand_t *rg_create_register_operand_by_id(int id)
{
	assert(id > REG_MIN && id < REG_MAX && "Incorrect id");
	texture_t *reg_text = cl_create_operand_texture(id);
	if (reg_text == NULL) {
		return NULL;
	}
	
	SDL_Rect cb = cl_get_code_button_size();
	int x = 0;
	int y = 0;
	SDL_Rect r = {.x = x, .y = y, .w = cb.w, .h = cb.h};
	btn_t *b = bt_create_btn(r, reg_text);
	if (b == NULL) {
		dw_free_texture(reg_text);
		return NULL;
	}

	operand_t *op = malloc(sizeof(operand_t));
	if (op == NULL) {
		bt_destroy_button(b);
		return NULL;
	}
	
	op->b = b;
	op->id = id;
	op->jptr = NULL;
	op->target_label_identity = 0;

	return op;
}




/* Function: rg_add_register_to_list
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	id: The id of the register that will be added to the list.
 *	
 * Return:
 *	void
 *
 */
void rg_add_register_to_list(int id)
{
	List *registers = rg_get_register_list();
	assert(NULL != registers && "Register pointer is NULL");
	assert(id > REG_MIN && id < REG_MAX && 
		   "The operand id is invalid");
	
	int list_size = List_count(registers);
	
	SDL_Rect cb = cl_get_code_button_size();
	int ofs = rg_get_panel_value_offset();
	
	if (list_size == 0){
		set_register_box_member(ofs + (list_size + 1)*2*cb.h + ofs, MEMBER_H);
	} else {
		set_register_box_member(ofs + (list_size + 1)*2*cb.h + 2*ofs, MEMBER_H);

	}

	texture_t *reg_text = cl_create_operand_texture(id);
	check_mem(reg_text);

	int x = register_box.x + ofs;

	int y = 0;		
	SDL_Rect r = {.x = x, .y = y, .w = cb.w, .h = cb.h};	
	btn_t *b = bt_create_btn(r, reg_text);
	check_mem(b);

	reg_t *new_register = create_register(id, b);
	check_mem(new_register);

	List_push(registers, new_register);

error:
	return;
}

static SDL_Rect get_register_hit_rect(const reg_t *reg)
{
	assert(reg != NULL && "The register pointer is NULL");
	assert(reg->b != NULL && "The register button pointer is NULL");

	/* bt_chk_rel_btn keeps the union's outer edges exclusive. */
	SDL_Rect hit_rect = {0};
	SDL_UnionRect(&reg->value.box, &reg->b->r, &hit_rect);
	assert(hit_rect.w > 0 && hit_rect.h > 0 &&
	       "The register interaction rectangle is empty");
	return hit_rect;
}

/* Returns the borrowed first register under a left-button release. */
static reg_t *find_released_register(void)
{
	List *registers = rg_get_register_list();
	assert(registers != NULL && "The registers pointer cannot be NULL");

	LIST_FOREACH(registers, first, next, cur) {
		reg_t *reg = cur->value;
		btn_t button = {
			.r = get_register_hit_rect(reg),
			.enabled = true
		};
		if (bt_chk_rel_btn(&button, NULL)) {
			return reg;
		}
	}
	return NULL;
}

/* Function: rg_draw_registers
 * -----------------------------------------------------------------------------
 * This function displays the list of register that will be available in a level
 *
 * Arguments:
 * 	registers: The list of registers that will be displayed
 *	
 * Return:
 *	void
 *
 */
void rg_draw_registers(float animation_limit)
{
	List *registers = rg_get_register_list();
	
	assert(registers != NULL && "Invalid pointer");
	(void)rg_refresh_heading();

	draw_register_box();
	draw_register_text();
	draw_value_boxes();
	g_register_highlight_value = g_register_highlight ?
		ha_get_value(animation_limit) : 0.0f;
	
	LIST_FOREACH(registers, first, next, cur){
		reg_t *reg = cur->value;
		btn_t *button = reg->b;
		SDL_Rect hover_rect = get_register_hit_rect(reg);
		if (g_register_highlight) {
			draw_register_button_highlight(button);
#if RG_HIGHLIGHT_REGISTER_VALUES
			draw_register_value_highlight(&reg->value, button);
#else
			vb_draw(&reg->value, C_WHITE);
#endif
		} else {
			bool hover = ax_chk_mouse_hover_rect(hover_rect);
			bt_draw_btn(button, sb_chk_rst_esc_menu_active(), hover);
			vb_draw(&reg->value, C_WHITE);
		}
	}
}

void rg_set_register_highlight_source(ui_highlight_source_t source,
									  bool enabled)
{
	g_register_highlight_sources = ui_highlight_source_set_enabled(
	    g_register_highlight_sources, source, enabled);
	g_register_highlight = g_register_highlight_sources != 0;
}

void rg_set_zero_flag_highlight_source(ui_highlight_source_t source,
									  bool enabled)
{
	g_zero_flag_highlight_sources = ui_highlight_source_set_enabled(
	    g_zero_flag_highlight_sources, source, enabled);
	g_zero_flag_highlight = g_zero_flag_highlight_sources != 0;
}

bool rg_get_register_highlight_progress(float *progress,
										float animation_limit)
{
	if (progress == NULL || !g_register_highlight) {
		return false;
	}
	if (!isfinite(animation_limit) || animation_limit <= 0.0f) {
		return false;
	}
	*progress = ha_get_progress();
	return true;
}

bool rg_get_zero_flag_highlight_progress(float *progress,
										float animation_limit)
{
	if (progress == NULL || !g_zero_flag_highlight ||
	    !isfinite(animation_limit) || animation_limit <= 0.0f) {
		return false;
	}
	*progress = ha_get_progress();
	return true;
}

#if RG_HIGHLIGHT_REGISTER_VALUES
static SDL_FRect grow_register_rect(SDL_Rect rect, float height_growth)
{
	SDL_FRect base = {
		.x = rect.x,
		.y = rect.y,
		.w = rect.w,
		.h = rect.h
	};
	return dw_grow_rect_height(base, height_growth);
}
#endif

static SDL_FRect get_highlighted_label_rect(SDL_Rect base_region,
											texture_t *texture,
											float pulse)
{
	int width = ax_get_texture_w_fit_h(base_region.h, texture);
	SDL_Rect label = {
		.x = base_region.x + (base_region.w - width) / 2,
		.y = base_region.y,
		.w = width,
		.h = base_region.h
	};
	SDL_FRect label_f = {
		.x = label.x,
		.y = label.y,
		.w = label.w,
		.h = label.h
	};
	return dw_grow_rect_height(
	    label_f, pulse * DW_TEXT_HIGHLIGHT_GROWTH_FACTOR);
}

static void draw_text_label_highlight(texture_t *texture,
										 SDL_Rect base_region,
										 float pulse,
										 SDL_Color color)
{
	SDL_FRect label = get_highlighted_label_rect(base_region, texture, pulse);
	dw_set_texture_color_mod(texture, color);
	dw_draw_texture_fit_h_f(label, texture);
	dw_set_texture_color_mod(texture, C_WHITE);
}

#if RG_HIGHLIGHT_REGISTER_VALUES
static void draw_register_value_highlight(vb_value_box_t *value, btn_t *button)
{
	float pulse = g_register_highlight_value;
	SDL_FRect animated_button = grow_register_rect(button->r, pulse);
	float gap = button->r.y - value->box.y - value->box.h;
	SDL_FRect box = grow_register_rect(value->box, pulse);
	box.y = animated_button.y - gap - box.h;
	draw_value_box_highlight(value, box, pulse);
}

static void draw_value_box_highlight(const vb_value_box_t *value,
									 SDL_FRect box,
									 float pulse)
{
	dw_draw_filled_rectangle_f_with_outline(box, C_BLACK, C_WHITE, 2.0f);
	if (value->t == NULL) {
		return;
	}

	SDL_Rect value_size = vb_get_size();
	SDL_Rect text_size = vb_get_text_size();
	int text_width = ax_get_texture_w_fit_h(text_size.h, value->t);
	SDL_Rect text = {
		.x = value->box.x + (value_size.w - text_width) / 2,
		.y = value->box.y + (value_size.h - text_size.h) / 2 +
		     (text_size.h / 5) / 2,
		.w = text_width,
		.h = text_size.h
	};
	SDL_FRect animated_text = grow_register_rect(text, pulse);
	animated_text.x = box.x + (box.w - animated_text.w) / 2.0f;
	animated_text.y = box.y + (box.h - animated_text.h) / 2.0f +
		     (text_size.h / 5.0f) / 2.0f;
	dw_draw_texture_fit_h_f(animated_text, value->t);
}
#endif

static void draw_register_button_highlight(btn_t *button)
{
	draw_text_label_highlight(button->t, button->r, g_register_highlight_value,
	                          C_WHITE);
}

/* Function: rg_get_registers_text_width
 *------------------------------------------------------------------------------
 * This function returns the width of the registers text drawn with a specficic
 * height.
 *
 * Arguments:
 *	h: height of the drawn registers text
 * 
 * Return:
 *	The width of the text of the registers text
 */
/* Function: rg_set_register_box
 *------------------------------------------------------------------------------
 * This funcion sets the dimensions of the register box
 *
 * Arguments:
 *	x: x coordinate.
 *	y: y coordinate.
 * 	w: width of the box.
 *	h: height of the box.
 * 
 * Return:
 *	Void.
 */
void rg_set_register_box(SDL_Rect r)
{
	assert(r.w > 0 && r.h > 0 && "Width and height must be > 0");
	register_box.x = r.x;
	register_box.y = r.y;
	register_box.w = r.w;
	register_box.h = r.h;
}

/* Function: draw_register_box
 *------------------------------------------------------------------------------
 * This function draws the box where the registers will be contained
 *
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 */
static void draw_register_box(void)
{
	dw_draw_filled_rectangle(register_box, C_GREY, C_GREY);
	
	int w = um_border_width();
	SDL_Rect b = {.x = register_box.x + w, .y = register_box.y + w,
				  .w = register_box.w - 2*w, .h = register_box.h - 2*w};
	dw_draw_filled_rectangle(b, C_BLACK, C_BLACK);

}

/* Function: draw_register_text
 *------------------------------------------------------------------------------
 * This functions receives a pair of coordinates where it will draw the register
 * text
 *
 * Arguments:
 *	x: the x coordinate of the text
 *	y: the y coordinate of the text
 *	h: height in pixels of the text to be drawn
 * 
 * Return:
 *	Void.
 *
 */
static void draw_register_text(void)
{
	SDL_Rect bounds = rg_get_heading_bounds();
	if (bounds.w > 0 && bounds.h > 0) {
		dw_draw_texture_fit_h(bounds, g_reg_text);
	}
}

/* Function: rg_chk_rel_in_reg
*------------------------------------------------------------------------------
* This functions verifies if the user clicked one of the registers available
* in the screen
*
* Arguments:
* 	registers: the list of registers to be verified
*	
* Return:
*	true if the user clicked over an instructions, false if otherwise
*
*/

bool rg_chk_rel_in_reg(void)
{
	List *registers = rg_get_register_list();
	assert(registers != NULL && "The registers pointer cannot be NULL");
	if (sb_chk_rst_esc_menu_active()) {
		return false;
	}
	return find_released_register() != NULL;
}

/* Function: rg_greate_operand_of_selected_register
*------------------------------------------------------------------------------
* Arguments:
*	
* Return:
*	The pointer to the clicked register in an operand form 
*
*/
operand_t *rg_create_sel_reg_op(void)
{
	reg_t *reg = find_released_register();
	if (reg == NULL) {
		return NULL;
	}

	operand_t *operand = rg_create_register_operand_by_id(reg->id);
	assert(operand != NULL && "Register operand construction failed");
	operand->b->r = reg->b->r;
	return operand;
}

int rg_get_register_value_box_x_coord_by_id(int id)
{
	assert(id > REG_MIN && id < REG_MAX && 
		   "Invalid register id");

	List *registers = rg_get_register_list();
	reg_t *c;
   	
	LIST_FOREACH(registers, first, next, cur){ 
		c = cur->value;
	   
	   	if (id == c->id){
			break;
	   	} 
   	}
   return c->value.box.x;
}

int rg_get_register_value_box_y_coord_by_id(int id)
{
	assert(id > REG_MIN && id < REG_MAX && 
		   "Invalid register id");

	List *registers = rg_get_register_list();
	reg_t *c;
   	
	LIST_FOREACH(registers, first, next, cur){ 
		c = cur->value;
	   
	   	if (id == c->id){
			break;
	   	} 
   	}
   return c->value.box.y;
}

/* Function: rg_get_flag_value_box_by_id
*------------------------------------------------------------------------------
* Arguments:
*	id: The id of the flag value box that will be retrieved	
*
* Return:
*	Copy to the requested value box
*/
vb_value_box_t rg_get_flag_value_box_by_id(int id)
{
	assert(id > FLAG_MIN && id < FLAG_MAX && "Invalid flag id");
	
	vb_value_box_t value;
	switch (id){
		case ZF:
			value = g_zf;
			break;
		default:
			value = g_zf;
			break;
	}
	return value;
}

/* Function: rg_get_register_value_box_by_id
*------------------------------------------------------------------------------
* Arguments:
*	id: The id of the value box that will be retrieved	
*
* Return:
*	Copy to the requested value box
*/
vb_value_box_t rg_get_register_value_box_by_id(int id)
{
	assert(id > REG_MIN && id < REG_MAX && 
		   "Invalid register id");

	List *registers = rg_get_register_list();
	reg_t *c;
   	
	LIST_FOREACH(registers, first, next, cur){ 
		c = cur->value;
	   
	   	if (id == c->id){
			break;
	   	} 
   	}
   return c->value;
}

/* Function: rg_reset_rflags
 * -----------------------------------------------------------------------------
 * Resets all the rflags values
 *
 * Arguments:
 * 	Void.
 *	
 * Return:
 *	Void.
 *
 */
void rg_reset_rflags(void)
{
	g_zf.value = NO_VALUE;
	dw_free_texture(g_zf.t);
	g_zf.t = NULL;
	g_zf.t = dw_create_text_tex(ax_char_dash, C_WHITE);
}

/* Function: rg_set_flag_value_box
 *------------------------------------------------------------------------------
 * Asseigns a value to a value box
 *
 * Arguments:
 *	id: id of the operand that will be set
 *	value: the value that wll be set
 *
 * Return:
 *	void.
 */
void rg_set_flag_value_box(int id, vb_value_box_t val)
{
	assert(id > FLAG_MIN && id < FLAG_MAX && "Invalid flag id");
	
	switch(id){
		case ZF:
			vb_copy(&g_zf, val, true);
			break;
		default:
			break;
	}

}

/* Function: rg_set_value_box_value
 *------------------------------------------------------------------------------
 * Puts a value in a register
 *
 * Arguments:
 *	id: id of the operand that will be set
 *	value: the value that wll be set
 *
 * Return:
 *	void.
 */
void rg_set_register_value_box(int id, vb_value_box_t val)
{
	assert(id > REG_MIN && id < REG_MAX && 
		   "Invalid register id");

	List *registers = rg_get_register_list();
	reg_t *c;
   	
	LIST_FOREACH(registers, first, next, cur){ 
		c = cur->value;
	   
	   	if (id == c->id){
			break;
	   	} 
   	}
	c->value.value = val.value;
	c->value.type = val.type;
	dw_free_texture(c->value.t);
	char *number = ax_number_to_string(val.value);	
   	c->value.t = dw_create_text_tex(number, C_WHITE);
	free(number);

}


