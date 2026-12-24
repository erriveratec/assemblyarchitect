#include <assert.h>
#include <stdlib.h>
#include <SDL_ttf.h>
#include "sdl_config.h"
#include "immediates_im.h"
#include "test_production_font.h"
#include "localization_l10n.h"

static vb_value_box_t shifted_immediate_value_box(int id);
static int register_destination_x(int id);
static int register_destination_y(int id);
static vb_value_box_t register_destination_value(int id);
static void capture_rail_rectangle(
	SDL_Rect rect, SDL_Color inner, SDL_Color outer);
#define im_get_imm_value_box_by_id shifted_immediate_value_box
#define rg_get_register_value_box_x_coord_by_id register_destination_x
#define rg_get_register_value_box_y_coord_by_id register_destination_y
#define rg_get_register_value_box_by_id register_destination_value
#define dw_draw_filled_rectangle capture_rail_rectangle
#include "../source/game_mechanics_mc.c"
#undef dw_draw_filled_rectangle
#undef rg_get_register_value_box_by_id
#undef rg_get_register_value_box_y_coord_by_id
#undef rg_get_register_value_box_x_coord_by_id
#undef im_get_imm_value_box_by_id

static SDL_Rect rectangles[4];
static int rectangle_count;
static int immediate_shift_x;
static SDL_Rect register_destination;

static vb_value_box_t shifted_immediate_value_box(int id)
{
	vb_value_box_t value = im_get_imm_value_box_by_id(id);
	value.box.x += immediate_shift_x;
	return value;
}

static int register_destination_x(int id)
{
	(void)id;
	return register_destination.x;
}

static int register_destination_y(int id)
{
	(void)id;
	return register_destination.y;
}

static vb_value_box_t register_destination_value(int id)
{
	(void)id;
	return (vb_value_box_t){.box = register_destination};
}

static void reach_operand(avatar_t *avatar, int op_id)
{
	const SDL_Rect avatar_size = get_avatar_size();
	const SDL_Rect value_size = vb_get_size();
	int expected_x;
	int expected_route_y = get_operand_y_dest(op_id);
	if (op_id > IMM_MIN && op_id < IMM_MAX) {
		expected_x = im_get_imm_value_box_x_coord_by_id(op_id) + immediate_shift_x;
	} else if (op_id == IB || op_id == OB) {
		expected_x = bf_get_buffer_value_box_x_coord_by_id(op_id);
		expected_route_y = get_avatar_route_y_for_carried_value(
			avatar, get_io_interaction_body_y(avatar, op_id) -
				value_size.h);
	} else {
		assert(op_id == IBOX || op_id == OBOX);
		expected_x = rg_get_ibox_x();
		if (op_id == IBOX) {
			expected_route_y -= 5 * value_size.h / 2 + vb_get_vertical_offset();
		}
	}
	assert(get_avatar_operand_x_dest(op_id) == expected_x);
	avatar->box = avatar_size;
	avatar->box.x = expected_x - avatar_size.w;
	const int expected_y = expected_route_y + avatar_size.h;
	avatar->box.y = expected_y - 1;
	reset_avatar_value_positions(avatar);
	const SDL_Rect start = avatar->box;
	const SDL_Rect carried = avatar->mainval.box;
	bool moving = true;
	for (int step = 0; step < 1000 && moving; step++) {
		moving = move_avatar_to_operand(avatar, op_id);
	}
	assert(!moving);
	assert(avatar->box.x == expected_x);
	assert(avatar->box.y == expected_y);
	assert(avatar->mainval.box.x - carried.x == avatar->box.x - start.x);
	assert(avatar->mainval.box.y - carried.y == avatar->box.y - start.y);
	if (op_id == IB || op_id == OB) {
		const SDL_Rect buffer = op_id == IB ?
			bf_get_input_buffer_bounds() : bf_get_output_buffer_bounds();
		const int destination_y = bf_get_buffer_value_box_y_coord_by_id(op_id);
		const SDL_Rect body = get_gripper_body(avatar->box);
		assert(destination_y == buffer.y +
			(buffer.h - value_size.h) / 2);
		if (op_id == IB) {
			assert(avatar->mainval.box.y ==
				buffer.y + buffer.h + GRIPPER_VALUE_CLEARANCE);
			assert(!SDL_HasIntersection(&avatar->mainval.box, &buffer));
			assert(body.y - GRIPPER_ARM_LENGTH >=
				buffer.y + buffer.h);
		} else {
			assert(buffer.y - (body.y + body.h) ==
				GRIPPER_BUFFER_CLEARANCE);
			assert(GRIPPER_BUFFER_CLEARANCE >= GRIPPER_ARM_WIDTH);
			assert(avatar->mainval.box.y + avatar->mainval.box.h <
				buffer.y);
			assert(!SDL_HasIntersection(&body, &buffer));
		}
		assert(abs(destination_y - avatar->mainval.box.y) <= buffer.h);
	}
}

static void capture_rail_rectangle(
	SDL_Rect rect, SDL_Color inner, SDL_Color outer)
{
	(void)inner;
	(void)outer;
	if (rectangle_count >= 4) {
		return;
	}
	rectangles[rectangle_count++] = rect;
}

static void test_io_rail(bool input)
{
	avatar_t *avatar = input ? &g_iavatar : &g_oavatar;
	avatar->id = input ? IAVATAR : OAVATAR;
	const int operands[] = {IMMUP0, IMMUP10, IMMUP_1, IB, OB,
		input ? IBOX : OBOX};
	for (size_t index = 0; index < sizeof(operands) / sizeof(operands[0]); index++) {
		reach_operand(avatar, operands[index]);
	}
	reach_operand(avatar, IMMUP0);
	const int connector_center_x = avatar->box.x + avatar->box.w / 2;
	const int rail_width = STAGE_RAIL_WIDTH;
	const SDL_Rect value = input ? rg_get_input_value_box_bounds() :
		rg_get_output_value_box_bounds();
	const int right_center_x =
		bf_get_buffer_value_box_x_coord_by_id(input ? IB : OB) +
		vb_get_size().w / 2;
	const horizontal_rail_geometry_t rail =
		get_io_rail_geometry(avatar, rail_width, right_center_x);
	assert(rail.x + rail_width / 2 == connector_center_x);
	assert(rail.width > 0);
	assert(rail.width == right_center_x - connector_center_x + rail_width);
	assert(rail.x + rail.width == right_center_x + rail_width / 2);

	for (int visible = 0; visible < 2; visible++) {
		im_set_imm_up_avail(visible != 0);
		rectangle_count = 0;
		if (input) {
			draw_iavatar();
		} else {
			draw_oavatar();
		}
		assert(rectangle_count == 4);
		assert(rectangles[0].x == rail.x);
		assert(rectangles[0].w == rail.width);
		assert(rectangles[0].h == rail_width);
		assert(rectangles[0].x + rail_width / 2 == connector_center_x);
		const int left_end_center_x = rectangles[1].x + rectangles[1].w / 2;
		assert(left_end_center_x == connector_center_x);
		assert(rectangles[3].x + rectangles[3].w / 2 == left_end_center_x);
		const SDL_Rect body = get_gripper_body(avatar->box);
		assert(SDL_HasIntersection(&rectangles[3], &body));
		assert(SDL_HasIntersection(&rectangles[3], &rectangles[0]));
		const int interaction_body_y = get_io_interaction_body_y(
			avatar, input ? IB : OB);
		const SDL_Rect body_size = get_gripper_body((SDL_Rect){
			.w = avatar->box.w,
			.h = avatar->box.h
		});
		const int body_center_y = interaction_body_y + body_size.h / 2;
		const int register_value_center_y =
			value.y + value.h / 2;
		const int rail_center_y = rectangles[0].y + rectangles[0].h / 2;
		assert(rail_center_y >= SDL_min(body_center_y, register_value_center_y));
		assert(rail_center_y <= SDL_max(body_center_y, register_value_center_y));
		assert(SDL_HasIntersection(&rectangles[1], &rectangles[0]));
		assert(SDL_HasIntersection(&rectangles[2], &rectangles[0]));
		assert(rectangles[2].x <= right_center_x);
		assert(rectangles[2].x + rectangles[2].w > right_center_x);
	}
}

static void test_buffer_transfers_are_vertical(void)
{
	mc_init_avatar();
	bf_create_input_list();
	bf_create_output_list();
	bf_add_output_to_list();

	reach_operand(&g_iavatar, IB);
	g_iavatar.secval.box = (SDL_Rect){
		.x = bf_get_buffer_value_box_x_coord_by_id(IB),
		.y = bf_get_buffer_value_box_y_coord_by_id(IB),
		.w = vb_get_size().w,
		.h = vb_get_size().h
	};
	g_iavatar.secval.visible_box = true;
	const int input_x = g_iavatar.secval.box.x;
	for (int step = 0; step < 1000 && retrieve_operand(&g_iavatar); step++) {
		assert(g_iavatar.secval.box.x == input_x);
	}
	assert(g_iavatar.secval.box.x == g_iavatar.mainval.box.x);
	assert(g_iavatar.secval.box.y == g_iavatar.mainval.box.y);

	reach_operand(&g_oavatar, OB);
	g_oavatar.secval.box = g_oavatar.mainval.box;
	g_oavatar.secval.visible_box = true;
	const SDL_Rect output_target = bf_get_output_buffer_value_box().box;
	for (int step = 0; step < 1000 && deliver_operand(&g_oavatar, OB); step++) {
		assert(g_oavatar.secval.box.x == output_target.x);
	}
	assert(SDL_RectEquals(&g_oavatar.secval.box, &output_target));

	bf_destroy_buffer_lists();
	mc_destroy_avatar_textures();
}

static void test_gripper_transfer(void)
{
	mc_init_avatar();
	const SDL_Rect source = rg_get_ibox_value_box().box;
	const SDL_Rect destination = rg_get_obox_value_box().box;
	avatar_t *const avatars[] = {&g_iavatar, &g_oavatar, &g_ravatar};
	for (size_t i = 0; i < sizeof(avatars) / sizeof(avatars[0]); i++) {
		avatar_t *avatar = avatars[i];
		const SDL_Rect body = get_gripper_body(avatar->box);
		const SDL_Rect carried = avatar->mainval.box;
		const int value_width = vb_get_size().w;
		assert(body.y >= avatar->box.y);
		assert(body.y + body.h <= avatar->box.y + avatar->box.h);
		assert(carried.x + carried.w / 2 == body.x + body.w / 2);
		assert(carried.y + carried.h == body.y);
		assert(get_gripper_separation(avatar, body) ==
			value_width + 2 * GRIPPER_VALUE_CLEARANCE);
		rectangle_count = 0;
		draw_avatar_gripper(avatar, body);
		assert(rectangle_count == 3);
		assert(SDL_RectEquals(&rectangles[0], &body));
		const SDL_Rect left_arm = rectangles[1];
		const SDL_Rect right_arm = rectangles[2];
		assert(left_arm.x == body.x);
		assert(right_arm.x + right_arm.w == body.x + body.w);
		assert(left_arm.w == right_arm.w);
		assert(left_arm.x + left_arm.w < right_arm.x);
		assert(left_arm.x + left_arm.w / 2 +
			right_arm.x + right_arm.w / 2 == 2 * (body.x + body.w / 2));

		avatar->mainval.visible_box = true;
		rectangle_count = 0;
		draw_avatar_gripper(avatar, body);
		assert(rectangles[1].x == body.x + 1);
		assert(rectangles[2].x + rectangles[2].w == body.x + body.w - 1);
		assert(rectangles[0].x == rectangles[1].x);
		assert(rectangles[0].x + rectangles[0].w ==
			rectangles[2].x + rectangles[2].w);
		avatar->mainval.visible_box = false;

		avatar->secval.visible_box = true;
		avatar->secval.box = carried;
		avatar->secval.box.x += carried.w + carried.h;
		rectangle_count = 0;
		draw_avatar_gripper(avatar, body);
		assert(rectangle_count == 3);
		const SDL_Rect open_body = rectangles[0];
		assert(open_body.w > body.w);
		assert(open_body.x == rectangles[1].x);
		assert(open_body.x + open_body.w == rectangles[2].x + rectangles[2].w);
		assert(open_body.y == body.y && open_body.h == body.h);
		avatar->secval.visible_box = false;

		avatar->secval.box = source;
		for (int step = 0; step < 1000 && retrieve_operand(avatar); step++) {
		}
		assert(SDL_RectEquals(&avatar->secval.box, &carried));
		for (int step = 0; step < 1000 && deliver_operand(avatar, OBOX); step++) {
		}
		assert(SDL_RectEquals(&avatar->secval.box, &destination));
	}
	mc_destroy_avatar_textures();
}

static void test_vertical_delivery_is_aligned(void)
{
	mc_init_avatar();
	avatar_t *const avatars[] = {&g_iavatar, &g_oavatar, &g_ravatar};
	const int destinations[] = {IBOX, OBOX, OBOX};
	for (size_t i = 0; i < sizeof(avatars) / sizeof(avatars[0]); i++) {
		avatar_t *avatar = avatars[i];
		avatar->secval.visible_box = false;
		bool moving = true;
		for (int step = 0; step < 1000 && moving; step++) {
			moving = move_avatar_to_operand(avatar, destinations[i]);
		}
		assert(!moving);
		const SDL_Rect target =
			get_operand_value_box(destinations[i]).box;
		assert(avatar->mainval.box.x == target.x);

		avatar->secval.box = avatar->mainval.box;
		avatar->secval.visible_box = true;
		const int delivery_x = avatar->secval.box.x;
		for (int step = 0; step < 1000 &&
		     deliver_operand(avatar, destinations[i]); step++) {
			assert(avatar->secval.box.x == delivery_x);
		}
		assert(avatar->secval.box.x == target.x);
		assert(avatar->secval.box.y == target.y);
	}
	mc_destroy_avatar_textures();
}

static void test_register_delivery_is_horizontal(void)
{
	mc_init_avatar();
	register_destination = (SDL_Rect){
		.x = dm_get_logical_width() / 2,
		.y = dm_get_logical_height() / 3,
		.w = vb_get_size().w,
		.h = vb_get_size().h
	};
	avatar_t *avatar = &g_ravatar;
	avatar->secval.visible_box = false;
	bool moving = true;
	for (int step = 0; step < 1000 && moving; step++) {
		moving = move_avatar_to_operand(avatar, RAX);
	}
	assert(!moving);
	assert(avatar->mainval.box.y == register_destination.y);

	avatar->secval.box = register_destination;
	avatar->secval.visible_box = true;
	const int retrieval_y = avatar->secval.box.y;
	for (int step = 0; step < 1000 &&
	     retrieve_operand(avatar); step++) {
		assert(avatar->secval.box.y == retrieval_y);
	}
	assert(avatar->secval.box.x == avatar->mainval.box.x);
	assert(avatar->secval.box.y == avatar->mainval.box.y);

	avatar->secval.box = avatar->mainval.box;
	avatar->secval.visible_box = true;
	const int delivery_y = avatar->secval.box.y;
	for (int step = 0; step < 1000 &&
	     deliver_operand(avatar, RAX); step++) {
		assert(avatar->secval.box.y == delivery_y);
	}
	assert(avatar->secval.box.x == register_destination.x);
	assert(avatar->secval.box.y == register_destination.y);
	mc_destroy_avatar_textures();
}

static void test_canonical_canvas(void)
{
	ax_set_fast_move_delta(false);
	im_layout_grid();
	assert(im_get_imm_value_box_by_id(IMMUP0).box.x == im_get_grid_bounds().x);
	const SDL_Rect original_register_box = rg_get_register_box();
	const SDL_Rect button_size = cl_get_code_button_size();
	const int value_offset = rg_get_panel_value_offset();
	const int register_heights[] = {
		2 * value_offset + 2 * button_size.h,
		3 * value_offset + 4 * button_size.h,
		3 * value_offset + 6 * button_size.h
	};
	for (size_t index = 0;
	     index < sizeof(register_heights) / sizeof(register_heights[0]);
	     index++) {
		SDL_Rect register_box = original_register_box;
		register_box.h = register_heights[index];
		register_box.y = (dm_get_logical_height() - register_box.h) / 2;
		rg_set_register_box(register_box);
		test_io_rail(true);
		test_io_rail(false);
	}
	const int original_left_end_center_x =
		rectangles[1].x + rectangles[1].w / 2;
	const int original_connector_center_x =
		g_oavatar.box.x + g_oavatar.box.w / 2;
	immediate_shift_x = im_get_cell_size().w;
	test_io_rail(true);
	test_io_rail(false);
	const int shifted_left_end_center_x = rectangles[1].x + rectangles[1].w / 2;
	const int shifted_connector_center_x = g_oavatar.box.x + g_oavatar.box.w / 2;
	assert(shifted_connector_center_x - original_connector_center_x == immediate_shift_x);
	assert(shifted_left_end_center_x - original_left_end_center_x ==
		shifted_connector_center_x - original_connector_center_x);
	immediate_shift_x = 0;
	rg_set_register_box(original_register_box);
}

int main(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(0, 1920, 1080, 32,
		SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	bf_set_input_box(bf_get_input_buffer_bounds());
	bf_set_output_box(bf_get_output_buffer_bounds());
	assert(im_init_imm_assets());
	assert(get_operand_x_dest(INVALID_OPERAND) == NO_VALUE);
	assert(get_operand_y_dest(INVALID_OPERAND) == NO_VALUE);
	avatar_t invalid_route = {.id = IAVATAR, .box = {10, 20, 30, 40}};
	SDL_Rect original = invalid_route.box;
	assert(!move_avatar_to_operand(&invalid_route, OBOX));
	assert(SDL_RectEquals(&invalid_route.box, &original));
	SDL_Rect register_panel = rg_get_panel_size();
	register_panel.x = dm_get_logical_width() / 2;
	register_panel.y = (dm_get_logical_height() - register_panel.h) / 2;
	rg_set_register_box(register_panel);
	rg_init_flag_and_vboxes();
	test_canonical_canvas();
	test_buffer_transfers_are_vertical();
	test_gripper_transfer();
	test_vertical_delivery_is_aligned();
	test_register_delivery_is_horizontal();
	rg_destroy_value_boxes();
	im_destroy_imm_assets();
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	return 0;
}
