#include <assert.h>
#include <stdlib.h>
#include "draw_dw.h"

static int g_test_drawn_y;
static bool g_test_reveal_result = true;
static SDL_Rect g_test_reveal_target;
#define dw_draw_rotated_texture_fits_h(x, y, h, angle, texture) \
	((void)(x), (void)(h), (void)(angle), (void)(texture), g_test_drawn_y = (y))
#define cw_get_code_program test_code_program
#define cw_get_instruction_y_coord test_instruction_y
#define cw_get_stage_code_box test_stage_code_box
static bool test_scroll_to_reveal(SDL_Rect target);
static SDL_Rect test_visible_code_rect(void);
#define cw_scroll_to_reveal test_scroll_to_reveal
#define cw_get_visible_code_rect test_visible_code_rect
#include "../source/arrow_ar.c"
#undef cw_get_visible_code_rect
#undef cw_scroll_to_reveal
#undef cw_get_code_program
#undef cw_get_instruction_y_coord
#undef cw_get_stage_code_box
#undef dw_draw_rotated_texture_fits_h

static code_program_t *g_test_program;
static int g_test_scroll_y;

const code_program_t *test_code_program(void)
{
	return g_test_program;
}

static void destroy_test_line(code_line_t *line)
{
	free(line);
}

int test_instruction_y(int position)
{
	assert(position >= 0 && position < cp_count(test_code_program()));
	return 100 + g_test_scroll_y + position * cl_get_code_button_size().h;
}

SDL_Rect test_stage_code_box(void)
{
	return (SDL_Rect){.x = 200};
}

static bool test_scroll_to_reveal(SDL_Rect target)
{
	g_test_reveal_target = target;
	return g_test_reveal_result;
}

static SDL_Rect test_visible_code_rect(void)
{
	return (SDL_Rect){.y = 0, .w = 1000, .h = 1000};
}

static void assert_centered(int position)
{
	SDL_Rect button = cl_get_code_button_size();
	SDL_Rect arrow = ar_get_arrow_wh();
	int instruction_y = test_instruction_y(position);
	int height_difference = button.h - arrow.h;
	int arrow_center = 2 * g_arrow_exec.box.y + arrow.h;
	int instruction_center = 2 * instruction_y + button.h;

	assert(g_arrow_exec.box.y == instruction_y + height_difference / 2);
	assert(g_arrow_exec.box.w == arrow.w);
	assert(g_arrow_exec.box.h == arrow.h);
	assert(arrow_center == instruction_center - height_difference % 2);
	if (height_difference % 2 == 0) {
		assert(arrow_center == instruction_center);
	}
}

static void move_to_instruction(int position, bool downward)
{
	int initial_y = g_arrow_exec.box.y;
	int target_y = test_instruction_y(position)
		+ (cl_get_code_button_size().h - ar_get_arrow_wh().h) / 2;
	int max_steps = abs(target_y - initial_y) + 1;
	bool arrived = false;

	for (int step = 0; step < max_steps && !arrived; step++) {
		int previous_y = g_arrow_exec.box.y;
		arrived = ar_move_execution_arrow(position);
		assert(arrived == (g_arrow_exec.box.y == target_y));
		if (downward) {
			assert(g_arrow_exec.box.y > previous_y);
			assert(g_arrow_exec.box.y <= target_y);
		} else {
			assert(g_arrow_exec.box.y < previous_y);
			assert(g_arrow_exec.box.y >= target_y);
		}
		if (step == 0) {
			assert(!arrived);
		}
	}
	assert(arrived);
	assert_centered(position);
	assert(ar_move_execution_arrow(position));
	assert_centered(position);
}

static void test_arrow_follows_scroll(void)
{
	ax_set_arrow_mdelta(false);
	g_test_scroll_y = 0;
	ar_reset_execution_arrow();
	move_to_instruction(2, true);
	const int scroll_steps[] = {15, 15, -15, -15, -15, 7};
	for (size_t i = 0; i < sizeof(scroll_steps) / sizeof(scroll_steps[0]);
	     i++) {
		g_test_scroll_y += scroll_steps[i];
		assert(ar_move_execution_arrow(2));
		assert_centered(2);
	}
	g_test_scroll_y -= 40;
	ar_display_arrow(AR_EXEC, 1.0f);
	assert_centered(2);
	assert(g_test_drawn_y == g_arrow_exec.box.y);
	move_to_instruction(0, false);
	g_test_scroll_y = 0;
}

static void test_reveal_gates_arrow_arrival(void)
{
	const bool saved_reveal_result = g_test_reveal_result;
	const SDL_Rect saved_reveal_target = g_test_reveal_target;
	ar_reset_execution_arrow();
	g_test_reveal_result = false;
	assert(!ar_move_execution_arrow(0));
	assert(g_arrow_exec.box.y + g_arrow_exec.box.h / 2 -
	       cl_get_code_button_size().h / 2 == g_test_reveal_target.y);
	assert(g_test_reveal_target.h == cl_get_code_button_size().h);

	g_test_reveal_result = true;
	assert(ar_move_execution_arrow(0));
	assert(g_arrow_exec.box.y + g_arrow_exec.box.h / 2 -
	       cl_get_code_button_size().h / 2 == g_test_reveal_target.y);

	ar_reset_execution_arrow();
	g_test_reveal_target = (SDL_Rect){.y = -1, .h = -1};
	g_test_reveal_result = true;
	assert(!ar_move_execution_arrow(3));
	assert(g_arrow_exec.box.y + g_arrow_exec.box.h / 2 -
	       cl_get_code_button_size().h / 2 == g_test_reveal_target.y);
	assert(g_test_reveal_target.h == cl_get_code_button_size().h);

	g_test_reveal_result = saved_reveal_result;
	g_test_reveal_target = saved_reveal_target;
	ar_reset_execution_arrow();
}

static void test_canonical_canvas(bool fast)
{
	ax_set_arrow_mdelta(fast);
	ar_reset_execution_arrow();
	assert_centered(0);
	assert(g_arrow_exec.box.x == test_stage_code_box().x - ar_get_arrow_wh().w);
	assert(g_arrow_exec.startx == g_arrow_exec.box.x);
	assert(g_arrow_exec.starty == g_arrow_exec.box.y);
	assert(g_arrow_exec.visible && g_arrow_exec.in_place);
	assert(g_arrow_exec.texture == g_exec_arrow);
	assert(g_arrow_exec.dir == AR_RIGHT && g_arrow_exec.travel == 0);
	assert(ar_move_execution_arrow(0));
	move_to_instruction(3, true);
	move_to_instruction(0, false);
	move_to_instruction(3, true);
	ar_hide_execution_arrow();
	ar_reset_execution_arrow();
	assert_centered(0);
	assert(g_arrow_exec.starty == g_arrow_exec.box.y);
	assert(g_arrow_exec.visible);
}

int main(void)
{
	g_test_program = cp_create(destroy_test_line);
	assert(g_test_program != NULL);
	for (int index = 0; index < 4; index++) {
		code_line_t *line = calloc(1, sizeof(*line));
		assert(line != NULL);
		assert(cp_insert(g_test_program, index, line) == CP_OK);
	}
	test_canonical_canvas(false);
	test_canonical_canvas(true);
	test_arrow_follows_scroll();
	test_reveal_gates_arrow_arrival();
	cp_destroy(g_test_program);
	return 0;
}
