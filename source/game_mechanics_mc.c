#include "game_mechanics_mc.h"

#include <SDL.h>
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include "ui/value_box_vb.h"
#include "aux.h"
#include "draw_dw.h"
#include "code_window_cw.h"
#include "code_program_cp.h"
#include "control_flow_cf.h"
#include "dimensions_dm.h"
#include "registers_rg.h" 
#include "buffers_bf.h"
#include "dbg.h"
#include "levels_lv.h"
#include "arrow_ar.h"
#include "immediates_im.h"
#include "media/audio_au.h"
#include "gameplay/win_condition_wc.h"

static const int AVATAR_WIDTH = 50;
static const int AVATAR_HEIGHT = 50;
static const int STAGE_RAIL_WIDTH = 4;
static const int STAGE_RAIL_END_WIDTH = 16;
static const int GRIPPER_BODY_WIDTH = 66;
static const int GRIPPER_BODY_HEIGHT = 12;
static const int GRIPPER_ARM_WIDTH = 6;
static const int GRIPPER_ARM_LENGTH = 24;
static const int GRIPPER_MAX_OPENING = 8;
static const int GRIPPER_VALUE_CLEARANCE = 1;
static const int GRIPPER_BUFFER_CLEARANCE = 6;
static const SDL_Color INPUT_RAIL_COLOR = {96, 16, 96, 255};
static const SDL_Color OUTPUT_RAIL_COLOR = {16, 96, 96, 255};
static const SDL_Color REGISTER_RAIL_COLOR = {112, 104, 16, 255};

static SDL_Rect get_avatar_size(void)
{
	SDL_Rect size = {
		.x = 0,
		.y = 0,
		.w = AVATAR_WIDTH,
		.h = AVATAR_HEIGHT
	};
	return size;
}

static bool g_play;
static bool run_ended;
static bool step_ended;

enum avatar_id{
	NOAVATAR,
	IAVATAR,
	OAVATAR,
	RAVATAR
};

static int g_invalid_operation_flag = NO_OPERATION;

typedef struct avatar_t{
	SDL_Rect box;
	int id;
	bool in_place;
	bool op2_retrieved;
	bool op1_retrieved;
	bool op_delivered;
	bool flag1;
	bool valop;
	vb_value_box_t mainval;
	vb_value_box_t secval;
	SDL_Color color;
} avatar_t;

static avatar_t g_iavatar;
static avatar_t g_oavatar;
static avatar_t g_ravatar; 

enum counter_actions{
	ADD_1,
	SUB_1,
	RESET_COUNTER,
	SET_COUNTER,
	GET_COUNTER,
};

static void execute_instruction(code_line_t *line, int line_pos);
static bool move_avatar_to_operand(avatar_t *avatar, int op_id);
static int get_operand_x_dest(int op_id);
static int get_avatar_operand_x_dest(int op_id);
static int get_operand_y_dest(int op_id);
static vb_value_box_t get_operand_value_box(int op_id);
bool set_operand_value_box(int op_id, vb_value_box_t val);
void operate_instruction(code_line_t *line, vb_value_box_t value);
void reset_avatar_no_pos(void);
static int handle_source_operand(code_line_t *line);
static void handle_destiny_operand(code_line_t *line, int avatar_id);
static bool retrieve_operand(avatar_t *avatar);
static bool deliver_operand(avatar_t *avatar, int op_id);
static bool is_operand_retrievable(int id);
static bool check_operand_has_value(int op_id);
static bool check_finishes_at_OB_correct_size(void);
static bool check_correct_code_size(void);
static bool handle_iavatar_source_operand(int op_id);
static bool handle_oavatar_source_operand(int op_id);
static bool handle_ravatar_source_operand(int op_id);
static bool check_avatar_has_value(avatar_t *avatar);
static void draw_iavatar(void);
static void draw_oavatar(void);
static void draw_ravatar(void);
bool cmp_substract(int op_id, vb_value_box_t val);
static void rflag_generator(avatar_t *avatar, int id);
/* Function: mc_is_executing
 * ----------------------------------------------------------------------------
 * Returns the state of the play variables for the levels that requires it
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
bool mc_is_executing(void)
{
	return g_play;
}

/* Function: mc_start_execution
 * ----------------------------------------------------------------------------
 * Sets the play variables for the levels that requires it 
 *
 * Arguments:
 *	state: State to which the play variable will be set
 *
 * Return:
 *	Void.
 */
void mc_start_execution(bool state)
{
	g_play = state;
}


/* Function: mc_reset_invalid_operation_flag
 * -----------------------------------------------------------------------------
 * Resets the invalid operation flag when the player has pressed stop
 * 
 * Arguments:
 * 	None.
 *
 * Return:
 *	void.
 */
void mc_reset_invalid_operation_flag(void)
{
	mc_set_operation_flag(NO_OPERATION);
}

/* Function: mc_get_operation_flag
 * -----------------------------------------------------------------------------
 * Returns the flag with the id of the invalid operation that was performed.
 * NO_OPERATION is used if everything is ok.
 * 
 * Arguments:
 * 	void.
 *
 * Return:
 *	flag_id:  The id with the flag of the invalid operation.
 */
int mc_get_operation_flag(void)
{
	return g_invalid_operation_flag;
}

/* Function: mc_set_invalid_operation_flag
 * -----------------------------------------------------------------------------
 * Sets the value of the invalid_operation flag accordingly.
 * 
 * Arguments:
 * 	flag_id: The id the invalidi operation.
 *
 * Return:
 *	void.
 */
void mc_set_operation_flag(int flag_id)
{
	g_invalid_operation_flag = flag_id;
}

/* Function: mc_destroy_avatar_textures
 * -------------------------------------
 * Destroys the textures of the value boxes of the avatar.
 *
 * Arguments:
 * 	void.
 *
 * Return:
 *	void.
 */
void mc_destroy_avatar_textures(void)
{
	dw_free_texture(g_iavatar.mainval.t);
	dw_free_texture(g_iavatar.secval.t);
	dw_free_texture(g_oavatar.mainval.t);
	dw_free_texture(g_oavatar.secval.t);
	dw_free_texture(g_ravatar.mainval.t);
	dw_free_texture(g_ravatar.secval.t);
}

static SDL_Rect get_gripper_body(SDL_Rect avatar_box)
{
	return (SDL_Rect){
		.x = avatar_box.x + avatar_box.w / 2 - GRIPPER_BODY_WIDTH / 2,
		.y = avatar_box.y + avatar_box.h / 2 - GRIPPER_BODY_HEIGHT / 2,
		.w = GRIPPER_BODY_WIDTH,
		.h = GRIPPER_BODY_HEIGHT
	};
}

static SDL_Rect get_gripper_carry_box(SDL_Rect body, SDL_Rect value_box)
{
	value_box.x = body.x + body.w / 2 - value_box.w / 2;
	value_box.y = body.y - value_box.h;
	return value_box;
}

static int get_io_interaction_body_y(const avatar_t *avatar, int op_id)
{
	const SDL_Rect buffer = op_id == IB ? bf_get_input_buffer_bounds() :
		bf_get_output_buffer_bounds();
	const SDL_Rect avatar_origin = {
		.w = avatar->box.w,
		.h = avatar->box.h
	};
	const SDL_Rect body = get_gripper_body(avatar_origin);
	const SDL_Rect value_box = vb_get_size();
	if (op_id == IB) {
		return buffer.y + buffer.h + GRIPPER_VALUE_CLEARANCE +
			value_box.h;
	}
	assert(op_id == OB);
	return buffer.y - GRIPPER_BUFFER_CLEARANCE - body.h;
}

static int get_io_rail_y(const avatar_t *avatar, int op_id,
						 SDL_Rect register_value_box)
{
	const int body_y = get_io_interaction_body_y(avatar, op_id);
	const SDL_Rect body = get_gripper_body((SDL_Rect){
		.w = avatar->box.w,
		.h = avatar->box.h
	});
	const int body_center_y = body_y + body.h / 2;
	const int register_value_center_y =
		register_value_box.y + register_value_box.h / 2;
	return body_center_y +
		(register_value_center_y - body_center_y) / 2 -
		STAGE_RAIL_WIDTH / 2;
}

static int get_avatar_route_y_for_carried_value(
	const avatar_t *avatar, int value_y)
{
	const SDL_Rect avatar_origin = {
		.w = avatar->box.w,
		.h = avatar->box.h
	};
	const SDL_Rect body = get_gripper_body(avatar_origin);
	const SDL_Rect carried_value =
		get_gripper_carry_box(body, vb_get_size());
	return value_y - carried_value.y - avatar->box.h;
}

static void reset_avatar_value_positions(avatar_t *avatar)
{
	avatar->mainval.box = get_gripper_carry_box(
		get_gripper_body(avatar->box), vb_get_size());
	avatar->secval.box = avatar->mainval.box;
}

/* Function: mc_init_avatar
 * -------------------------------------
 * Arguments:
 * 	void.
 *
 * Return:
 *	void.
 */
void mc_init_avatar(void)
{
	SDL_Rect avatar = get_avatar_size();
	SDL_Rect ib = bf_get_input_buffer_bounds();
	g_iavatar.id = IAVATAR;
	g_iavatar.box.x = bf_get_buffer_value_box_x_coord_by_id(IB);	
	g_iavatar.box.y = ib.y + ib.h + avatar.h;
	g_iavatar.box.w = avatar.w;
	g_iavatar.box.h = avatar.h;

	g_iavatar.mainval.visible_box = false;
	g_iavatar.secval.visible_box = false;
	g_iavatar.in_place = false;
	g_iavatar.op2_retrieved = false;
	g_iavatar.op1_retrieved = false;
	g_iavatar.op_delivered = false;
	g_iavatar.flag1 = false;
	g_iavatar.valop = false;

	g_iavatar.mainval.value = NO_VALUE;
	g_iavatar.secval.value = NO_VALUE;
	reset_avatar_value_positions(&g_iavatar);

	g_iavatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	g_iavatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	g_iavatar.color = C_MAGENTA;

	SDL_Rect ob = bf_get_output_buffer_bounds();
	g_oavatar.id = OAVATAR;
	g_oavatar.box.x = bf_get_buffer_value_box_x_coord_by_id(OB);	
	g_oavatar.box.y = ob.y - 2*avatar.h;
	g_oavatar.box.w = avatar.w;
	g_oavatar.box.h = avatar.h;

	g_oavatar.mainval.visible_box = false;
	g_oavatar.secval.visible_box = false;
	g_oavatar.in_place = false;
	g_oavatar.op2_retrieved = false;
	g_oavatar.op1_retrieved = false;
	g_oavatar.op_delivered = false;
	g_oavatar.flag1 = false;
	g_oavatar.valop = false;

	g_oavatar.mainval.value = NO_VALUE;
	g_oavatar.secval.value = NO_VALUE;
	reset_avatar_value_positions(&g_oavatar);
	g_oavatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	g_oavatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	g_oavatar.color = C_CYAN;

	SDL_Rect rb = rg_get_register_box();
	
	g_ravatar.id = RAVATAR;
	g_ravatar.box.x = rb.x + rb.w - 2*avatar.w;
	g_ravatar.box.y = rb.y + rb.h/2 - avatar.h/2; 
	g_ravatar.box.w = avatar.w;
	g_ravatar.box.h = avatar.h;

	g_ravatar.mainval.visible_box = false;
	g_ravatar.secval.visible_box = false;
	g_ravatar.in_place = false;
	g_ravatar.op2_retrieved = false;
	g_ravatar.op1_retrieved = false;
	g_ravatar.op_delivered = false;
	g_ravatar.flag1 = false;
	g_ravatar.valop = false;

	g_ravatar.mainval.value = NO_VALUE;
	g_ravatar.secval.value = NO_VALUE;
	reset_avatar_value_positions(&g_ravatar);
	g_ravatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	g_ravatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);

	g_ravatar.color = C_YELLOW;
}
/* Function: mc_reset_avatar
 * -------------------------------------
 * Arguments:
 * 	void.
 *
 * Return:
 *	void.
 */
void mc_reset_avatar(void)
{
	dw_free_texture(g_iavatar.mainval.t);
	g_iavatar.mainval.t = NULL;
	dw_free_texture(g_iavatar.secval.t);
	g_iavatar.secval.t = NULL;
	
	dw_free_texture(g_oavatar.mainval.t);
	g_oavatar.mainval.t = NULL;
	dw_free_texture(g_oavatar.secval.t);
	g_oavatar.secval.t = NULL;

	dw_free_texture(g_ravatar.mainval.t);
	g_ravatar.mainval.t = NULL;
	dw_free_texture(g_ravatar.secval.t);
	g_ravatar.secval.t = NULL;

	mc_init_avatar();	
}

/* Function: reset_avatar_no_pos
 * -------------------------------------
 * Arguments:
 * 	void.
 *
 * Return:
 *	None.
 */
void reset_avatar_no_pos(void)
{
	g_iavatar.mainval.visible_box = false;
	g_iavatar.secval.visible_box = false;
	g_iavatar.in_place = false;
	g_iavatar.op2_retrieved = false;
	g_iavatar.op1_retrieved = false;
	g_iavatar.op_delivered = false;
	g_iavatar.flag1 = false;
	g_iavatar.valop = false;
	reset_avatar_value_positions(&g_iavatar);

	g_iavatar.mainval.value = NO_VALUE;
	dw_free_texture(g_iavatar.mainval.t);
	g_iavatar.mainval.t = NULL;
	g_iavatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);
	
	g_iavatar.secval.value = NO_VALUE;
	dw_free_texture(g_iavatar.secval.t);
	g_iavatar.secval.t = NULL;
	g_iavatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);


	g_oavatar.mainval.visible_box = false;
	g_oavatar.secval.visible_box = false;
	g_oavatar.in_place = false;
	g_oavatar.op2_retrieved = false;
	g_oavatar.op1_retrieved = false;
	g_oavatar.op_delivered = false;
	g_oavatar.flag1 = false;
	g_oavatar.valop = false;
	reset_avatar_value_positions(&g_oavatar);

	g_oavatar.mainval.value = NO_VALUE;
	dw_free_texture(g_oavatar.mainval.t);
	g_oavatar.mainval.t = NULL;
	g_oavatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);

	g_oavatar.secval.value = NO_VALUE;
	dw_free_texture(g_oavatar.secval.t);
	g_oavatar.secval.t = NULL;
	g_oavatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);

	g_ravatar.mainval.visible_box = false;
	g_ravatar.secval.visible_box = false;
	g_ravatar.in_place = false;
	g_ravatar.op2_retrieved = false;
	g_ravatar.op1_retrieved = false;
	g_ravatar.op_delivered = false;
	g_ravatar.flag1 = false;
	g_ravatar.valop = false;
	reset_avatar_value_positions(&g_ravatar);

	g_ravatar.mainval.value = NO_VALUE;
	dw_free_texture(g_ravatar.mainval.t);
	g_ravatar.mainval.t = NULL;
	g_ravatar.mainval.t = dw_create_text_tex(ax_char_dash, C_WHITE);

	g_ravatar.secval.value = NO_VALUE;
	dw_free_texture(g_ravatar.secval.t);
	g_ravatar.secval.t = NULL;
	g_ravatar.secval.t = dw_create_text_tex(ax_char_dash, C_WHITE);

}
typedef struct horizontal_rail_geometry_t {
	int x;
	int width;
} horizontal_rail_geometry_t;

static horizontal_rail_geometry_t get_io_rail_geometry(
	const avatar_t *avatar, int rail_width, int rail_right_center_x)
{
	/* Align the left rail-end center with the avatar connector at IMMUP0. */
	const int avatar_destination_x = get_avatar_operand_x_dest(IMMUP0);
	const int connector_center_x = avatar_destination_x + avatar->box.w / 2;
	const int rail_left_x = connector_center_x - rail_width / 2;
	const int horizontal_rail_width =
		rail_right_center_x - connector_center_x + rail_width;
	assert(rail_width > 0 && avatar->box.w > 0);
	assert(horizontal_rail_width > 0);
	return (horizontal_rail_geometry_t){
		.x = rail_left_x,
		.width = horizontal_rail_width
	};
}

static SDL_Rect get_io_rail_connector(SDL_Rect body, SDL_Rect rail)
{
	const int joint_y = body.y + (body.h - rail.h) / 2;
	return (SDL_Rect){
		.x = body.x + (body.w - rail.h) / 2,
		.y = SDL_min(rail.y, joint_y),
		.w = rail.h,
		.h = SDL_abs(rail.y - joint_y) + rail.h
	};
}

static int get_gripper_separation(const avatar_t *avatar, SDL_Rect body)
{
	const SDL_Rect value_size = vb_get_size();
	const int carrying_separation =
		value_size.w + 2 * GRIPPER_VALUE_CLEARANCE;
	if (avatar->secval.visible_box == false) {
		return carrying_separation;
	}

	const SDL_Rect target = get_gripper_carry_box(body, avatar->secval.box);
	const int64_t x_distance = (int64_t)avatar->secval.box.x - target.x;
	const int64_t y_distance = (int64_t)avatar->secval.box.y - target.y;
	const double distance = sqrt(
		(double)x_distance * (double)x_distance +
		(double)y_distance * (double)y_distance);
	const int opening_distance = value_size.w + value_size.h;
	if (distance >= opening_distance) {
		return carrying_separation + GRIPPER_MAX_OPENING;
	}
	const int opening = (int)(distance * GRIPPER_MAX_OPENING /
		opening_distance);
	return carrying_separation + opening;
}

static void draw_avatar_gripper(const avatar_t *avatar, SDL_Rect body)
{
	const int center_x = body.x + body.w / 2;
	const int separation = !avatar->mainval.visible_box &&
		!avatar->secval.visible_box ?
		body.w - 2 * GRIPPER_ARM_WIDTH :
		get_gripper_separation(avatar, body);
	const int arm_y = body.y - GRIPPER_ARM_LENGTH;

	const SDL_Rect left_arm = {
		.x = center_x - separation / 2 - GRIPPER_ARM_WIDTH,
		.y = arm_y,
		.w = GRIPPER_ARM_WIDTH,
		.h = GRIPPER_ARM_LENGTH
	};
	const SDL_Rect right_arm = {
		.x = center_x + separation / 2,
		.y = arm_y,
		.w = GRIPPER_ARM_WIDTH,
		.h = GRIPPER_ARM_LENGTH
	};
	const SDL_Rect visual_body = {
		.x = left_arm.x,
		.y = body.y,
		.w = right_arm.x + right_arm.w - left_arm.x,
		.h = body.h
	};
	dw_draw_filled_rectangle(visual_body, avatar->color, avatar->color);
	dw_draw_filled_rectangle(left_arm, avatar->color, avatar->color);
	dw_draw_filled_rectangle(right_arm, avatar->color, avatar->color);
}

/* Function: draw_iavatar
 * ----------------------------------------------------------------------------
 * Draws the iavatar and its corresponding rail
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
static void draw_iavatar(void)
{
	const SDL_Rect register_value_box = rg_get_input_value_box_bounds();
	int rail_w = STAGE_RAIL_WIDTH;

	const int rail_right_center_x =
		bf_get_buffer_value_box_x_coord_by_id(IB) + vb_get_size().w / 2;
	const horizontal_rail_geometry_t rail =
		get_io_rail_geometry(&g_iavatar, rail_w, rail_right_center_x);
	int y = get_io_rail_y(&g_iavatar, IB, register_value_box);
	int h = rail_w;

	SDL_Rect r1 = {.x = rail.x, .y = y, .w = rail.width, .h = h};
	dw_draw_filled_rectangle(r1, INPUT_RAIL_COLOR, INPUT_RAIL_COLOR);

	int rail_end_w = STAGE_RAIL_END_WIDTH;

	int rail_end_x = rail.x - (rail_end_w - rail_w)/2;
	int rail_end_y = y - (rail_end_w - rail_w)/2;
	SDL_Rect r2 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r2, INPUT_RAIL_COLOR, INPUT_RAIL_COLOR);

	rail_end_x = rail.x + rail.width - (rail_end_w - rail_w) + rail_w/2;

	SDL_Rect r3 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r3, INPUT_RAIL_COLOR, INPUT_RAIL_COLOR);

	const SDL_Rect body = get_gripper_body(g_iavatar.box);
	const SDL_Rect r4 = get_io_rail_connector(body, r1);
	dw_draw_filled_rectangle(r4, INPUT_RAIL_COLOR, INPUT_RAIL_COLOR);

	draw_avatar_gripper(&g_iavatar, body);

	if (g_iavatar.mainval.visible_box == true){
		vb_draw(&g_iavatar.mainval, g_iavatar.color);
	}
	if (g_iavatar.secval.visible_box == true){
		vb_draw(&g_iavatar.secval, g_iavatar.color);
	}
}

/* Function: draw_oavatar
 * ----------------------------------------------------------------------------
 * Draws the iavatar and its corresponding rail
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
static void draw_oavatar(void)
{
	const SDL_Rect register_value_box = rg_get_output_value_box_bounds();
	int rail_w = STAGE_RAIL_WIDTH;

	const int rail_right_center_x =
		bf_get_buffer_value_box_x_coord_by_id(OB) + vb_get_size().w / 2;
	const horizontal_rail_geometry_t rail =
		get_io_rail_geometry(&g_oavatar, rail_w, rail_right_center_x);
	int y = get_io_rail_y(&g_oavatar, OB, register_value_box);
	int h = rail_w;
	
	SDL_Rect r1 = {.x = rail.x, .y = y, .w = rail.width, .h = h};
	dw_draw_filled_rectangle(r1, OUTPUT_RAIL_COLOR, OUTPUT_RAIL_COLOR);

	int rail_end_w = STAGE_RAIL_END_WIDTH;

	int rail_end_x = rail.x - (rail_end_w - rail_w)/2;
	int rail_end_y = y - (rail_end_w - rail_w)/2;
	
	SDL_Rect r2 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r2, OUTPUT_RAIL_COLOR, OUTPUT_RAIL_COLOR);

	rail_end_x = rail.x + rail.width - (rail_end_w - rail_w) + rail_w/2;
	SDL_Rect r3 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r3, OUTPUT_RAIL_COLOR, OUTPUT_RAIL_COLOR);

	const SDL_Rect body = get_gripper_body(g_oavatar.box);
	const SDL_Rect r4 = get_io_rail_connector(body, r1);
	dw_draw_filled_rectangle(r4, OUTPUT_RAIL_COLOR, OUTPUT_RAIL_COLOR);

	draw_avatar_gripper(&g_oavatar, body);

	if (g_oavatar.mainval.visible_box == true){
		vb_draw(&g_oavatar.mainval, g_oavatar.color);
	}
	if (g_oavatar.secval.visible_box == true){
		vb_draw(&g_oavatar.secval, g_oavatar.color);
	}
}

/* Function: draw_ravatar
 * ----------------------------------------------------------------------------
 * Draws the iavatar and its corresponding rail
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
void draw_ravatar(void)
{
	SDL_Rect ibox = rg_get_input_value_box_bounds();
	SDL_Rect rb = rg_get_register_box();
	int reg_ofs =  rg_get_panel_value_offset();
	int rail_w = STAGE_RAIL_WIDTH;

	int rx = ibox.x + ibox.w/2;
	int ry = rb.y + reg_ofs;
	int rw = rail_w;
	int rh = rb.h - 2*reg_ofs;
	
	SDL_Rect r1 = {.x = rx, .y = ry, .w = rw, .h = rh};
	dw_draw_filled_rectangle(r1, REGISTER_RAIL_COLOR, REGISTER_RAIL_COLOR);
	
	const SDL_Rect body = get_gripper_body(g_ravatar.box);
	const int joint_x = body.x + (body.w - rail_w) / 2;
	const SDL_Rect r2 = {
		.x = SDL_min(rx, joint_x),
		.y = body.y + (body.h - rail_w) / 2,
		.w = SDL_abs(rx - joint_x) + rail_w,
		.h = rail_w
	};
	dw_draw_filled_rectangle(r2, REGISTER_RAIL_COLOR, REGISTER_RAIL_COLOR);

	int rail_end_w = STAGE_RAIL_END_WIDTH;

	int rail_end_x = rx - (rail_end_w - rail_w)/2;
	int rail_end_y = ry - (rail_end_w - rail_w)/2;

	SDL_Rect r3 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r3, REGISTER_RAIL_COLOR, REGISTER_RAIL_COLOR);

	rail_end_y = ry + rh - (rail_end_w - rail_w) + rail_w/2;
	SDL_Rect r4 = {.x = rail_end_x, .y = rail_end_y, .w = rail_end_w, 
				   .h = rail_end_w};
	dw_draw_filled_rectangle(r4, REGISTER_RAIL_COLOR, REGISTER_RAIL_COLOR);

	draw_avatar_gripper(&g_ravatar, body);

	if (g_ravatar.mainval.visible_box == true){
		vb_draw(&g_ravatar.mainval, g_ravatar.color);
	}
	if (g_ravatar.secval.visible_box == true){
		vb_draw(&g_ravatar.secval, g_ravatar.color);
	}
}

/* Function: mc_draw_avatar
 * ----------------------------------------------------------------------------
 * Draws all avatars of the screen
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	Void.
 */
void mc_draw_avatar(void)
{
	draw_iavatar();
	draw_oavatar();
	draw_ravatar();
	
}

/* Function: execution_counter
 * -----------------------------------------------------------------------------
 * Arguments:
 *	action: action of the execution counter
 *
 * Return:
 *	void.
 */
int execution_counter(int action, int set)
{
	static int execution_counter = 1;
	switch (action){
		case ADD_1:
			execution_counter += 1;
			break;
		case SUB_1: 
			execution_counter -= 1;
			break;
		case RESET_COUNTER:
			execution_counter = 1;
			break;
		case SET_COUNTER:
			execution_counter = set;
			break;
		case GET_COUNTER:
			break;
	}	

	return execution_counter;
}

/* Function: get_operand_y_dest
 * -----------------------------------------------------------------------------
 * Arguments:
 *	op_id: id of the operand
 *
 * Return:
 *	y coordinate destination for the avatar.
 */
static int get_operand_y_dest(int op_id)
{
	int y;
	if (op_id > REG_MIN && op_id < REG_MAX){
		y = rg_get_register_value_box_y_coord_by_id(op_id);
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		y = rg_get_flag_value_box_by_id(op_id).box.y;
	} else if (op_id > BUF_MIN && op_id < BUF_MAX){
		y = bf_get_buffer_value_box_y_coord_by_id(op_id);	
	} else if (op_id > IMM_MIN && op_id < IMM_MAX){
		y = im_get_imm_value_box_y_coord_by_id(op_id) 
					+  get_avatar_size().h;
	} else if (op_id == IBOX){
		y = rg_get_ibox_y();
	} else if (op_id == OBOX){
		y = rg_get_obox_y();
	} else {
		return NO_VALUE;
	}
	return y;
}

/* Function: get_operand_x_dest
 * -----------------------------------------------------------------------------
 * Arguments:
 *	op_id: id of the operand
 *
 * Return:
 *	x coordinate destination for the avatar.
 */
static int get_operand_x_dest(int op_id)
{
	int x;
	if (op_id > REG_MIN && op_id < REG_MAX){
		x = rg_get_register_value_box_x_coord_by_id(op_id);
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		x = rg_get_flag_value_box_by_id(op_id).box.x;
	} else if (op_id > BUF_MIN && op_id < BUF_MAX){
		x = bf_get_buffer_value_box_x_coord_by_id(op_id);	
	} else if (op_id > IMM_MIN && op_id < IMM_MAX){
		x = im_get_imm_value_box_by_id(op_id).box.x;
	} else if (op_id == IBOX || op_id == OBOX){
		x = rg_get_ibox_x();
	} else {
		return NO_VALUE;
	}
	return x;
}

static int get_avatar_operand_x_dest(int op_id)
{
	const SDL_Rect avatar_size = get_avatar_size();
	if (op_id > REG_MIN && op_id < REG_MAX){
		return get_operand_x_dest(op_id) + 1.5*avatar_size.w;
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		return get_operand_x_dest(op_id) - 1.5*avatar_size.w;
	}
	return get_operand_x_dest(op_id);
}

/* Function: move_avatar_to_operand
 * -----------------------------------------------------------------------------
 * Arguments:
 *	operand_id: The id of the operand where the avatar will move
 *
 * Return:
 *	bool indicanting if there still movement pending
 */
static bool move_avatar_to_operand(avatar_t *avatar, int op_id)
{
	assert(op_id > REG_MIN && op_id < RGBOX_MAX &&
		   "Invalid operand");

	SDL_Rect avtr = get_avatar_size();
	bool mov = false;
	const int x = get_avatar_operand_x_dest(op_id);
	if (x == NO_VALUE) {
		return false;
	}
	int y;

	SDL_Rect vb = vb_get_size();
	int vbox_offset = vb_get_vertical_offset();
	if (op_id > REG_MIN && op_id < REG_MAX){
		y = get_avatar_route_y_for_carried_value(
			avatar, get_operand_y_dest(op_id));
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		y = get_operand_y_dest(op_id);
	} else if (op_id > IMM_MIN && op_id < IMM_MAX){
		y = get_operand_y_dest(op_id);
	} else if (op_id == IB || op_id == OB){
		const int carried_value_y =
			get_io_interaction_body_y(avatar, op_id) - vb.h;
		y = get_avatar_route_y_for_carried_value(avatar,
			carried_value_y);
	} else if (op_id == IBOX){
		if (avatar->id == RAVATAR){
			y = get_operand_y_dest(op_id) + vbox_offset;
		} else{
			y = get_operand_y_dest(op_id) - 2.5*vb.h - vbox_offset;
		}
	} else if (op_id == OBOX){
		if (avatar->id == RAVATAR){
			y = get_operand_y_dest(op_id) - 2.5*vb.h - 2*vbox_offset;
		} else if (avatar->id == OAVATAR){
			y = get_operand_y_dest(op_id);
		} else {
			return false;
		}
	} else {
		return mov;
	}
	
	int mdelta = ax_get_move_delta();
//	int xd = ax_get_x_delta_div(avatar->value.box.x, x, avatar->value.box.y, y);
//	xd = mdelta/xd;
//	int yd = ax_get_y_delta_div(avatar->value.box.x, x, avatar->value.box.y, y);
//	yd = mdelta/yd;

//	printf("xd = %d, yd = %d\n", xd, yd);

	//printf("x = %d, y = %d\n", x, y);
	//printf("avatar->box.x = %d, avatar->box.y= %d\n", avatar->box.x, avatar->box.y);
	if (avatar->box.x < x){
		int delta = ax_get_movement_delta(avatar->box.x, x, mdelta);
		avatar->box.x += delta;
		avatar->mainval.box.x += delta;
		mov = true;
	//	puts("esto deberia pasar");
	//printf("avatar->box.x = %d, avatar->box.y= %d\n", avatar->box.x, avatar->box.y);
	} else if (avatar->box.x > x){
		int delta = ax_get_movement_delta(avatar->box.x, x, mdelta);
		avatar->box.x -= delta;
		avatar->mainval.box.x -= delta;
		mov = true;
	}
	
	/* Operand route coordinates retain their original avatar-height offset. */
	const int route_y = avatar->box.y - avtr.h;
	if (route_y != y){
		const int delta = ax_get_movement_delta(route_y, y, mdelta);
		const int step = route_y < y ? delta : -delta;
		avatar->box.y += step;
		avatar->mainval.box.y += step;
		mov = true;
	}

	return mov;
}

/* Function: get_operand_value_box
 * -----------------------------------------------------------------------------
 * Arguments:
 *	op_id: the id of the operand the avatar will retrieve, does not contains
 *	texture
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
static vb_value_box_t get_operand_value_box(int op_id)
{
	assert((op_id > REG_MIN && op_id < REG_MAX) 
		   || (op_id > FLAG_MIN &&  op_id < FLAG_MAX)
		   || (op_id > BUF_MIN &&  op_id < BUF_MAX) 
		   || (op_id > RGBOX_MIN &&  op_id < RGBOX_MAX) 
		   || (op_id > IMM_MIN &&  op_id < IMM_MAX) 
		   && "The operand id is invalid");
	
	vb_value_box_t op_value_box = {.value = NO_VALUE};

	if (op_id > REG_MIN && op_id < REG_MAX){
		op_value_box = rg_get_register_value_box_by_id(op_id);	
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		op_value_box = rg_get_flag_value_box_by_id(op_id);	
	} else if (op_id > IMM_MIN && op_id < IMM_MAX){
		op_value_box = im_get_imm_value_box_by_id(op_id);	
	} else if (op_id == IB){
		op_value_box = bf_get_input_buffer_value_box();
	} else if (op_id == OB){
		op_value_box = bf_get_output_buffer_value_box();
	} else if (op_id == IBOX){
		op_value_box = rg_get_ibox_value_box();
	} else if (op_id == OBOX){
		op_value_box = rg_get_obox_value_box();
	}
	return op_value_box;
}

/* Function: check_avatar_has_value
 * -----------------------------------------------------------------------------
 * Determines if an avatar is holding a value
 * 
 * Arguments:
 *	avatar: the id of the avatar that will be checked
 *
 * Return:
 *	bool indicating if the avatar has a value
 */
static bool check_avatar_has_value(avatar_t *avatar)
{
	assert(avatar != NULL && "Avatar pointer is NULL");
	
	bool valid_value = true;
	if (avatar->mainval.value == NO_VALUE){
		valid_value = false;
	}
	return valid_value;
}

/* Function: check_operand_has_value
 * -----------------------------------------------------------------------------
 * Checks if an operand does not has a valid value
 * 
 *	Arguments:
 *	op_id: the id of the operand the avatar will retrieve
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
static bool check_operand_has_value(int op_id)
{
	assert((op_id > REG_MIN && op_id < REG_MAX)
		   || (op_id > FLAG_MIN && op_id < FLAG_MAX)
		   || (op_id > BUF_MIN &&  op_id < BUF_MAX) 
		   || (op_id > RGBOX_MIN &&  op_id < RGBOX_MAX) && 
		   "The operand id is invalid");

	vb_value_box_t op_value_box = get_operand_value_box(op_id);

	bool value = true;
	if (op_value_box.value == NO_VALUE){
		value = false;
	}
	return value;
}

/* Function: set_operand_value_box
 * -----------------------------------------------------------------------------
 * This function sets the value of the operand with the value of the avatar.
 *
 * Arguments:
 *	op_id: the id of the operand the avatar will set
 *  val: the avatar value box that will modify the operand.
 *
 * Return:
 *	bool indicating if the operation performed was valid
 */
bool set_operand_value_box(int op_id, vb_value_box_t val)
{
	assert(((op_id > REG_MIN && op_id < REG_MAX) 
			|| (op_id > FLAG_MIN && op_id < FLAG_MAX) 
			|| (op_id > BUF_MIN && op_id < BUF_MAX) 
			|| (op_id > RGBOX_MIN && op_id < RGBOX_MAX)) && 
		    "The operand id is invalid");
	
	bool operation_valid = true;

	if (op_id > REG_MIN && op_id < REG_MAX){
		rg_set_register_value_box(op_id, val);	
	} else if (op_id > FLAG_MIN && op_id < FLAG_MAX){
		rg_set_flag_value_box(op_id, val);	
	} else if (op_id == OB){
		bf_set_output_buffer_value_box(val);	
	} else if (op_id == IBOX){
		rg_set_ibox_value_box(val);	
	} else if (op_id == OBOX){
		rg_set_obox_value_box(val);	
	}
	return operation_valid;
}

/* Function: cmp_substract
 * -----------------------------------------------------------------------------
 * Substract the current value of the operand with the value provided 
 * by the avatar.
 * if the operand value is not valid, it returns an invalid operation.
 *  
 * Arguments:
 *	op_id: the id of the operand the avatar will retrieve
 *  val: the avatar value box that will modify the operand.
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
bool cmp_substract(int op_id, vb_value_box_t val)
{ 
	assert(op_id > REG_MIN && op_id < BUF_MAX && 
		   "The operand id is invalid");
	
	bool operation_valid = true;

	if (op_id > REG_MIN && op_id < REG_MAX){
		vb_value_box_t cur_val = rg_get_register_value_box_by_id(op_id);
		if (cur_val.value == NO_VALUE){
			operation_valid = false;	
		} else {
			cur_val.value -= val.value;
			vb_copy(&g_ravatar.mainval, cur_val, false);
			g_ravatar.mainval.visible_box = true;
		}
	} 	
	return operation_valid;
}

/* Function: add_operand_value_box
 * -----------------------------------------------------------------------------
 * Adds the current value of the operand with the value provided by the avatar.
 * if the operand value is not valid, it returns an invalid operation.
 *  
 * Arguments:
 *	op_id: the id of the operand the avatar will retrieve
 *  val: the avatar value box that will modify the operand.
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
bool add_operand_value_box(int op_id, vb_value_box_t val)
{ 
	assert(op_id > REG_MIN && op_id < BUF_MAX && 
		   "The operand id is invalid");
	
	bool operation_valid = true;

	if (op_id > REG_MIN && op_id < REG_MAX){
		vb_value_box_t cur_val = rg_get_register_value_box_by_id(op_id);
		if (cur_val.value == NO_VALUE){
			operation_valid = false;	
		} else {
			cur_val.value += val.value;
			rg_set_register_value_box(op_id, cur_val);	
		}
	} else if (op_id == OB){
		bf_set_output_buffer_value_box(val);	
	}
	return operation_valid;
}
/* Function: operate_instruction
 * -----------------------------------------------------------------------------
 * Arguments:
 *	line: line of code that will be executed
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
void operate_instruction(code_line_t *line, vb_value_box_t value)
{
	bool op_status;
	switch (line->ins->id){
		case MOV:
			op_status = set_operand_value_box(line->op1->id, value);
			if (op_status == false){
				mc_set_operation_flag(REG_VALUE_INVALID);
			}
			break;
		case ADD:
			op_status = add_operand_value_box(line->op1->id, value);
			if (op_status == false){
				mc_set_operation_flag(REG_VALUE_INVALID);
			}
			break;
		case CMP:
			op_status = cmp_substract(line->op1->id, value);
			if (op_status == false){
				mc_set_operation_flag(REG_VALUE_INVALID);
			}
			break;
	}
	if (wc_matches_expected_prefix() == false){
		mc_set_operation_flag(INVALID_OUTPUT_VALUE);
	} else if (wc_matches_expected_prefix() == true && line->op1->id == OB){
		if (g_sfx_ready) Mix_PlayChannel(-1, g_sfx_run_correct_val, 0);
	}
}

/* Function: deliver_operand
 * -----------------------------------------------------------------------------
 * This function is merely aesthetic, and it makes the delivery of the operand
 *
 * Arguments:
 *	op_id: the id of where the operand will be delivered
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
static bool deliver_operand(avatar_t *avatar, int op_id)
{
	vb_value_box_t v = get_operand_value_box(op_id);

	int x = v.box.x;
	int y = v.box.y;	
	
	bool mov = false;

	int mdelta = ax_get_move_delta();
	if (avatar->secval.box.x < x){
		int delta = ax_get_movement_delta(avatar->secval.box.x, x, mdelta/2);
		avatar->secval.box.x += delta;
		mov = true;
	} else if (avatar->secval.box.x > x){
		int delta = ax_get_movement_delta(avatar->secval.box.x, x, mdelta/2);
		avatar->secval.box.x -= delta;
		mov = true;
	}
	if (avatar->secval.box.y < y){
		int delta = ax_get_movement_delta(avatar->secval.box.y, y, mdelta/2);
		avatar->secval.box.y += delta;
		mov = true;
	} else if (avatar->secval.box.y > y){
		int delta = ax_get_movement_delta(avatar->secval.box.y, y, mdelta/2);
		avatar->secval.box.y -= delta;
		mov = true;
	}
	return mov;
}

/* Function: retrieve_operand
 * -----------------------------------------------------------------------------
 * This function moves the avatar value box. Is an aesthetic functions
 * as it does not changes the avatar box value
 *
 * Arguments:
 *	avatar: the avatar that will be animated
 *
 * Return:
 *	bool indicating if part of the retriving is pending
 */
static bool retrieve_operand(avatar_t *avatar)
{
	const SDL_Rect target = get_gripper_carry_box(
		get_gripper_body(avatar->box), avatar->secval.box);
	const int x = target.x;
	const int y = target.y;

	bool mov = false;

	int mdelta = ax_get_move_delta();
	if (avatar->secval.box.x < x){
		int delta = ax_get_movement_delta(avatar->secval.box.x, x, mdelta/2);
		avatar->secval.box.x += delta;
		mov = true;
	} else if (avatar->secval.box.x > x){
		int delta = ax_get_movement_delta(avatar->secval.box.x, x, mdelta/2);
		avatar->secval.box.x -= delta;
		mov = true;
	}
	if (avatar->secval.box.y < y){
		int delta = ax_get_movement_delta(avatar->secval.box.y, y, mdelta/2);
		avatar->secval.box.y += delta;
		mov = true;
	} else if (avatar->secval.box.y > y){
		int delta = ax_get_movement_delta(avatar->secval.box.y, y, mdelta/2);
		avatar->secval.box.y -= delta;
		mov = true;
	}
	return mov;
}
/* Function: is_operand_retrievable
 * -----------------------------------------------------------------------------
 * Arguments:
 *	id: The id of the operand that will be verified if it is retrivable
 *
 * Return:
 *	bool inticating if the operand is retrievable or not.
 */
static bool is_operand_retrievable(int id)
{
	bool retrievable = true;
	
	if (id == IB){
		int list_size = get_input_buffer_list_size();
		if (list_size == 0){
			retrievable = false;
		}
	}
	return retrievable;
}

/* Function: handle_ivatar_operand
 * -----------------------------------------------------------------------------
 * Performs the action of handling and moving the ivatar in the cases that are
 * applicable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static bool handle_iavatar_source_operand(int op_id)
{
	bool mov_pending = true;
	mov_pending = move_avatar_to_operand(&g_iavatar, op_id);
	if (mov_pending == false 
		&& g_iavatar.in_place == false 
		&& g_iavatar.op2_retrieved == false){
		g_iavatar.in_place = true;
		if (op_id == IB && is_operand_retrievable(op_id) == true){
			vb_value_box_t b = get_operand_value_box(op_id);
			vb_copy(&g_iavatar.mainval, b, false);
			g_iavatar.mainval.visible_box = false;
			vb_copy(&g_iavatar.secval, b, true);
			g_iavatar.secval.visible_box = true;
		} else if (op_id > IMM_MIN 
				   && op_id < IMM_MAX 
				   && is_operand_retrievable(op_id) == true){
			vb_value_box_t b = get_operand_value_box(op_id);
			vb_copy(&g_iavatar.mainval, b, false);
			g_iavatar.mainval.visible_box = false;
			vb_copy_for_transport(&g_iavatar.secval, &b);
			g_iavatar.secval.visible_box = true;
		}
		else if (op_id == IB && is_operand_retrievable(op_id) == false){
			mc_set_operation_flag(INPUT_BUFFER_EMPTY);
		}
	}
	return mov_pending;
}

/* Function: handle_rvatar_operand
 * -----------------------------------------------------------------------------
 * Performs the action of handling and moving the rvatar in the cases that are
 * applicable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static bool handle_ravatar_source_operand(int op_id)
{
	bool mov_pending = true;

	mov_pending = move_avatar_to_operand(&g_ravatar, op_id);
	if (mov_pending == false 
		&& g_ravatar.in_place == false ){
	//	&& g_ravatar.op2_retrieved == false){
		g_ravatar.in_place = true;
		if (check_operand_has_value(op_id) == true){
			vb_value_box_t b = get_operand_value_box(op_id);
			vb_copy(&g_ravatar.mainval, b, false);
			g_ravatar.mainval.visible_box = false;
			vb_copy(&g_ravatar.secval, b, true);
			g_ravatar.secval.visible_box = true;

			rg_reset_ibox();
		}
		else if (cl_is_op_reg(op_id)){
			mc_set_operation_flag(REG_VALUE_INVALID);
		} else {
			mc_set_operation_flag(FLAG_VALUE_INVALID);
		}
	}
	return mov_pending;
}

/* Function: handle_ravatar_cmp
 * -----------------------------------------------------------------------------
 * Performs the action of handling and moving the rvatar in the cases that are
 * applicable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static bool handle_ravatar_cmp_source(int op_id)
{
	bool mov_pending = true;

	mov_pending = move_avatar_to_operand(&g_ravatar, op_id);

	if (mov_pending == false
		&& g_ravatar.in_place == false 
		&& g_ravatar.op1_retrieved == false){
		g_ravatar.in_place = true;
		if (check_operand_has_value(op_id) == true){
			vb_value_box_t b = get_operand_value_box(op_id);
			vb_copy(&g_ravatar.secval, b, true);
			g_ravatar.secval.visible_box = true;
		}
		else {
			mc_set_operation_flag(REG_VALUE_INVALID);
		}
	}
	return mov_pending;
}



/* Function: handle_ovatar_operand
 * -----------------------------------------------------------------------------
 * Performs the action of handling and moving the ovatar in the cases that are
 * applicable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Void.
 */
static bool handle_oavatar_source_operand(int op_id)
{
	int mov_pending = true;

	mov_pending = move_avatar_to_operand(&g_oavatar, op_id);
	
	if (mov_pending == false && g_oavatar.in_place == false &&
								g_oavatar.op2_retrieved == false){

		g_oavatar.in_place = true;
		if (check_operand_has_value(op_id) == true){
			vb_value_box_t b = get_operand_value_box(op_id);
			vb_copy(&g_oavatar.mainval, b, false);
			g_oavatar.mainval.visible_box = false;
			vb_copy(&g_oavatar.secval, b, true);
			g_oavatar.secval.visible_box = true;
			rg_reset_obox();
		}
		else {
			mc_set_operation_flag(REG_VALUE_INVALID);
		}
	}
	return mov_pending;
}

/* Function: handle_source_operand
 * -----------------------------------------------------------------------------
 * Moves the corresponding avatar depending of the kind of source operand that
 * the instruction is using.
 *
 * Arguments:
 *	line: the code line that will be executed
 *
 * Return:
 *	Avatar id, including the avatar holding ZF while a branch awaits the arrow
 */
static int handle_source_operand(code_line_t *line)
{
	assert(line != NULL && "The value of line cannot be NULL");
	int op_qty = cl_get_instruction_operand_quantity(line->ins->id);
	int mov_pending = NO_VALUE;
	int avatar_id = NOAVATAR;

	if(op_qty == TWO_OPERANDS){
		if (check_operand_has_value(IBOX) == true){
			mov_pending = handle_ravatar_source_operand(IBOX);	
			avatar_id = RAVATAR;
		} else if (line->ins->id == CMP 
				   && check_avatar_has_value(&g_ravatar) == true
				   && g_ravatar.op2_retrieved == true
				   && g_ravatar.op1_retrieved == false){
			mov_pending = handle_ravatar_cmp_source(line->op1->id);	
			avatar_id = RAVATAR;
		} else if (check_avatar_has_value(&g_ravatar) == true){
			mov_pending = false;
			avatar_id = RAVATAR;
		} else if (cl_is_op_reg(line->op2->id)
				   && check_operand_has_value(OBOX) == false 
				   && check_avatar_has_value(&g_oavatar) == false){
			if (g_ravatar.op2_retrieved == false) {
				mov_pending = handle_ravatar_source_operand(line->op2->id);	
			}
			avatar_id = RAVATAR;
		} else if (line->op2->id == IB){
			if (g_iavatar.op2_retrieved == false){
				mov_pending = handle_iavatar_source_operand(line->op2->id);	
			}
			avatar_id = IAVATAR;
		} else if (line->op2->id > IMM_MIN && line->op2->id < IMM_MAX){
			if (g_iavatar.op2_retrieved == false){
				mov_pending = handle_iavatar_source_operand(line->op2->id);	
			}
			avatar_id = IAVATAR;
		} else if (check_operand_has_value(OBOX) == true){
			mov_pending = handle_oavatar_source_operand(OBOX);	
			avatar_id = OAVATAR;
		} else if (check_avatar_has_value(&g_oavatar) == true){
			mov_pending = false;
			avatar_id = OAVATAR;
		}

	} else if(op_qty == ONE_OPERAND){
		if (line->ins->id == JE || line->ins->id == JNE){
			if (g_ravatar.op1_retrieved == false){
				mov_pending = handle_ravatar_source_operand(ZF);
			}
			avatar_id = RAVATAR;
		}
	}

	if (mov_pending == false){
		bool retrieve_pending; 
		
		if (avatar_id == RAVATAR 
			&& (line->ins->id == JE || line->ins->id == JNE)
			&& g_ravatar.op1_retrieved == false){
			retrieve_pending = retrieve_operand(&g_ravatar);
			if (retrieve_pending == false){
				g_ravatar.op1_retrieved = true;
				g_ravatar.op2_retrieved = true;
				g_ravatar.op_delivered = true;
				g_ravatar.in_place = false;
				g_ravatar.secval.visible_box = false;
				g_ravatar.mainval.visible_box = true;
				g_ravatar.mainval.box = g_ravatar.secval.box;
			}
		} else if (avatar_id == RAVATAR 
			&& line->ins->id == CMP			
			&& g_ravatar.op2_retrieved == true
			&& g_ravatar.op1_retrieved == false){
			retrieve_pending = retrieve_operand(&g_ravatar);
			if (retrieve_pending == false){
				g_ravatar.op1_retrieved = true;
				g_ravatar.in_place = false;
				g_ravatar.secval.visible_box = false;
				g_ravatar.mainval.visible_box = true;
				g_ravatar.mainval.box = g_ravatar.secval.box;
			}
		} else if (avatar_id == RAVATAR 
				   && op_qty == TWO_OPERANDS
				   && g_ravatar.op2_retrieved == false){
			retrieve_pending = retrieve_operand(&g_ravatar);
			if (retrieve_pending == false){
				g_ravatar.op2_retrieved = true;
				g_ravatar.in_place = false;
				g_ravatar.secval.visible_box = false;
				g_ravatar.mainval.visible_box = true;
				g_ravatar.mainval.box = g_ravatar.secval.box;
			}
		} else if (avatar_id == IAVATAR){
			retrieve_pending = retrieve_operand(&g_iavatar);
			if (retrieve_pending == false){
				g_iavatar.op2_retrieved = true;
				g_iavatar.in_place = false;
				g_iavatar.secval.visible_box = false;
				g_iavatar.mainval.visible_box = true;
				g_iavatar.mainval.box = g_iavatar.secval.box;
			}
		} else if (avatar_id == OAVATAR && g_oavatar.op2_retrieved == false){
			retrieve_pending = retrieve_operand(&g_oavatar);
			if (retrieve_pending == false){
				g_oavatar.op2_retrieved = true;
				g_oavatar.in_place = false;
				g_oavatar.secval.visible_box = false;
				g_oavatar.mainval.visible_box = true;
				g_oavatar.mainval.box = g_oavatar.secval.box;
				if (line->op1->id == OB){
					bf_add_output_to_list();
				}
			}
		}
	}
	return avatar_id;
}

/* Function: rflag_generator 
 * -----------------------------------------------------------------------------
 * This function sets the flag in the second value box, according to the 
 * contents of the first value box
 *
 * Arguments:
 *	avatar: The avatar that will be used to generate the flag.
 * 	id: The id of the flag that will be generated.
 *
 * Return:
 *	void.
 */
static void rflag_generator(avatar_t *avatar, int id)
{
	vb_value_box_t flag;
	switch(id){
		case ZF:
			if (avatar->mainval.value == 0){
				flag = avatar->mainval;
				flag.value = 1;
				vb_copy(&g_ravatar.secval, flag, true);
			} else if (avatar->mainval.value != 0){
				flag = avatar->mainval;
				flag.value = 0;
				vb_copy(&g_ravatar.secval, flag, true);
			}
			break;
	}	
}


/* Function: handle_destiny_operand
 * -----------------------------------------------------------------------------
 * Arguments:
 *	line: the code line that will be executed
 *
 * Return:
 *	void.
 */
static void handle_destiny_operand(code_line_t *line, int avatar_id)
{
	assert(line != NULL && "The value of line cannot be NULL");
	int mov_pending = NO_VALUE;
	
	if (avatar_id == RAVATAR 
		&& line->ins->id == CMP 
		&& g_ravatar.op2_retrieved == true
		&& g_ravatar.op1_retrieved == true
		&& g_ravatar.op_delivered == false){
			mov_pending = move_avatar_to_operand(&g_ravatar, ZF);
		/* ZF needs the subtraction, which waits for the execution arrow. */
		if (mov_pending == false && g_ravatar.in_place == false
			&& g_ravatar.valop == true){
			rflag_generator(&g_ravatar, ZF);
			g_ravatar.in_place = true;
			g_ravatar.mainval.visible_box = true;
			g_ravatar.secval.visible_box = true;
			g_ravatar.secval.box = g_ravatar.mainval.box;
		}
		if (mov_pending == false && g_ravatar.in_place == true){
			int deliver_pending;
			deliver_pending = deliver_operand(&g_ravatar, ZF);
			if (deliver_pending == false){
				g_ravatar.op_delivered = true;
				g_ravatar.secval.visible_box = false;
			}
		}
	} else if (avatar_id == RAVATAR 
			   && line->ins->id != CMP
			   && g_ravatar.op2_retrieved == true
			   && g_ravatar.op_delivered == false){
		if (cl_is_op_reg(line->op1->id) == true){
			mov_pending = move_avatar_to_operand(&g_ravatar, line->op1->id);
		} else {
			mov_pending = move_avatar_to_operand(&g_ravatar, OBOX);
		}
		if (mov_pending == false && g_ravatar.in_place == false){
			g_ravatar.in_place = true;
			g_ravatar.mainval.visible_box = false;
			g_ravatar.secval.visible_box = true;
			g_ravatar.secval.box = g_ravatar.mainval.box;
		}
		if (mov_pending == false){
			int deliver_pending;
			if (cl_is_op_reg(line->op1->id) == true){
				deliver_pending = deliver_operand(&g_ravatar, line->op1->id);
			} else {
				deliver_pending = deliver_operand(&g_ravatar, OBOX);
			}
			if (deliver_pending == false){
				g_ravatar.op_delivered = true;
				g_ravatar.secval.visible_box = false;
			}
		}
	}
	
	if (avatar_id == IAVATAR && g_iavatar.op2_retrieved == true){
		mov_pending = move_avatar_to_operand(&g_iavatar, IBOX);
		if (mov_pending == false && g_iavatar.in_place == false){
			g_iavatar.in_place = true;
			g_iavatar.mainval.visible_box = false;
			g_iavatar.secval.visible_box = true;
			g_iavatar.secval.box = g_iavatar.mainval.box;
		}
		if (mov_pending == false){
			int deliver_pending = deliver_operand(&g_iavatar, IBOX);
			if (deliver_pending == false){
				g_iavatar.op_delivered = true;
				g_iavatar.secval.visible_box = false;
			}
		}
	}
	if (avatar_id == OAVATAR && g_oavatar.op2_retrieved == true){
		mov_pending = move_avatar_to_operand(&g_oavatar, line->op1->id);
		if (mov_pending == false && g_oavatar.in_place == false){
			g_oavatar.in_place = true;
			g_oavatar.mainval.visible_box = false;
			g_oavatar.secval.visible_box = true;
			g_oavatar.secval.box = g_oavatar.mainval.box;
		}
		if (mov_pending == false){
			int deliver_pending = deliver_operand(&g_oavatar ,line->op1->id);
			if (deliver_pending == false){
				g_oavatar.op_delivered = true;
				g_oavatar.mainval.visible_box = false;
			}
		}
	}
}

/* Function: check_code_size
 * -----------------------------------------------------------------------------
 * Verifies if the code develped by the player complies with the code size set
 * for that given level
 *
 * Arguments:
 *	void.
 *
 * Return:
 *	bool with the state if the level complies with the code size.
 */
static bool check_correct_code_size(void)
{
	bool within_limit = false;
	
	int code_size = cp_count(cw_get_code_program());
	int instructions_limit = lv_get_level_instructions_limit();

	if (code_size <= instructions_limit){
		within_limit = true;
	}
	
	return within_limit;
}


/* Function: check_finishes_at_OB_correct_size
 * -----------------------------------------------------------------------------
 * Verifies if the elements in the output list are the same as the output list
 * and if the input buffer still have values and if there are any values
 * pending processing in the input buffer. Checks if code complies with 
 * the limit of instructions set for the level
 *
 * Arguments:
 *	void.
 *
 * Return:
 *	void.
 */
static bool check_finishes_at_OB_correct_size(void)
{
	bool finished = false;
	
	bool win = wc_is_satisfied();
	int input_buffer_size = get_input_buffer_list_size();
	bool correct_code_size = check_correct_code_size();

	if (win == true && input_buffer_size !=0) {
	//	mc_set_operation_flag(UNPROCESSED_IB_VALUES);
	} else if (win == true && correct_code_size == false) {
		mc_set_operation_flag(EXCEEDS_CODE_LIMIT);
	} else if (win == true && input_buffer_size == 0){
		finished = true;
	} 

	return finished;	
}

/* Function: execute_instruction
 * -----------------------------------------------------------------------------
 * Arguments:
 *	The code line that will be executed
 *
 * Return:
 *	void.
 */
static void execute_instruction(code_line_t *line, int line_pos)
{
	assert(line != NULL && "The value of line cannot be NULL");
	
	int buffer_inputs = get_input_buffer_list_size();
	int avatar_id = NOAVATAR;	
	bool arrow_in_place = ar_move_execution_arrow(line_pos);
	mc_set_step_ended(false);

	if (line->ins->id == LABEL && arrow_in_place == true){
		line->state = EXECUTED;
		reset_avatar_no_pos();
	} else if (line->ins->id == JMP && arrow_in_place == true){
		cf_apply_jump_execution(cw_get_code_program(), line);
		reset_avatar_no_pos();
	} else if (buffer_inputs != CW_EMPTY 
			  || line->state == IN_EXECUTION 
			  || line->state == COMPLETE){
		line->state = IN_EXECUTION;
		avatar_id = handle_source_operand(line);
		handle_destiny_operand(line, avatar_id);
	
		bool rst = false;
		if (avatar_id == RAVATAR 
			&& g_ravatar.op2_retrieved == true 
			&& (g_ravatar.op_delivered == true 
				|| g_ravatar.op1_retrieved == true)
			&& arrow_in_place == true){
			
			if (line->ins->id == CMP){
				if (g_ravatar.op_delivered == false 
					&& g_ravatar.valop == false){
					g_ravatar.valop = true;
					operate_instruction(line, g_ravatar.mainval);
				} else if (g_ravatar.op_delivered == true){
					set_operand_value_box(ZF, g_ravatar.secval);
					operate_instruction(line, g_ravatar.mainval);
					line->state = EXECUTED;
					mc_set_step_ended(true);
					rst = true;
				}
			} else if (line->ins->id == JE){
				if (g_ravatar.mainval.value == 1){
				cf_apply_jump_execution(cw_get_code_program(), line);
				} else if (g_ravatar.mainval.value == 0){
					line->state = EXECUTED;
				}
				reset_avatar_no_pos();
			} else if (line->ins->id == JNE){
				if (g_ravatar.mainval.value == 0){
				cf_apply_jump_execution(cw_get_code_program(), line);
				} else if (g_ravatar.mainval.value == 1){
					line->state = EXECUTED;
				}
				reset_avatar_no_pos();
			} else if (cl_is_op_reg(line->op1->id) == true){
				operate_instruction(line, g_ravatar.mainval);
				line->state = EXECUTED;
				mc_set_step_ended(true);
				rst = true;
			} else{
				set_operand_value_box(OBOX, g_ravatar.mainval);
				rst = true;
			}
			if (rst == true){
				reset_avatar_no_pos();
			}
		}

		if (avatar_id == IAVATAR && g_iavatar.op2_retrieved == true && 
			g_iavatar.op_delivered == true && arrow_in_place == true){
			set_operand_value_box(IBOX, g_iavatar.mainval);
			reset_avatar_no_pos();
		}
		if (avatar_id == OAVATAR && g_oavatar.op2_retrieved == true && 
			g_oavatar.op_delivered == true && arrow_in_place == true){
			operate_instruction(line, g_oavatar.mainval);
			line->state = EXECUTED;
			mc_set_step_ended(true);
			reset_avatar_no_pos();
		}	
	}
}

/* Function: mc_set_run_ended
 * -----------------------------------------------------------------------------
 * Sets the fun ended variable
 *
 * Arguments:
 *	state: state to which the variable will be set.
 *
 * Return:
 *	Void.
 */
void mc_set_run_ended(bool state)
{
	run_ended = state;
}

/* Function: mc_get_run_ended
 * -----------------------------------------------------------------------------
 * Returns the run_ended variable.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Run ended variable.
 */
bool mc_get_run_ended(void)
{
	return run_ended;
}

/* Function: mc_set_step_ended
 * -----------------------------------------------------------------------------
 * Sets the step ended variable
 *
 * Arguments:
 *	state: state to which the variable will be set.
 *
 * Return:
 *	Void.
 */
void mc_set_step_ended(bool state)
{
	step_ended = state;
}

/* Function: mc_get_step_ended
 * -----------------------------------------------------------------------------
 * Returns the step_ended variable.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	Run ended variable.
 */
bool mc_get_step_ended(void)
{
	return step_ended;
}

/* Function: mc_run_code
 * -----------------------------------------------------------------------------
 * Arguments:
 *	none.
 *
 * Return:
 *	true if a step is pending, false if otherwise
 */
void mc_run_code(void)
{
	mc_set_run_ended(false);
	const code_program_t *program = cw_get_code_program();
	int code_size = cp_count(program);
	
	for (int i = 0; i < code_size; i++){
		code_line_t *line = cp_get(program, i);
		if (line == NULL) {
			fprintf(stderr, "execution: missing program line %d\n", i);
			return;
		}
		if (line->state != EXECUTED){
			execute_instruction(line, i);
			if (check_finishes_at_OB_correct_size() == true) {
				mc_set_run_ended(true);
				return;
			}
			if (mc_is_executing() ||
			    mc_get_operation_flag() != NO_OPERATION ||
			    line->state != EXECUTED) {
				return;
			}
			/* A jump may have made earlier lines executable again. */
			for (int index = 0; index < code_size; index++) {
				code_line_t *candidate = cp_get(program, index);
				if (candidate == NULL) {
					fprintf(stderr, "execution: missing program line %d\n",
					        index);
					return;
				}
				if (candidate->state != EXECUTED) {
					return;
				}
			}
			break;
		}
	}
	mc_set_run_ended(true);
	int output_buffer_size = get_output_buffer_list_size();
	int win_list_size = wc_get_expected_output_size();
	if (output_buffer_size < win_list_size){
		mc_set_operation_flag(OUTPUT_BUFFER_INCOMPLETE);
	}
	return;
	
}














































