#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

#include "code_layout_cly.h"

static void test_challenge_frame_clipping(void)
{
	SDL_Rect frame = {0};
	assert(cly_calculate_challenge_frame_rect(
		(SDL_Rect){.x = 8, .y = 12, .w = 20, .h = 10},
		(SDL_Rect){.x = 10, .y = 10, .w = 30, .h = 30}, 5, &frame));
	assert(SDL_RectEquals(&frame, &(SDL_Rect){.x = 10, .y = 10, .w = 23, .h = 17}));
	assert(!cly_calculate_challenge_frame_rect(
		(SDL_Rect){.x = 8, .y = 12, .w = 20, .h = 10},
		(SDL_Rect){.x = 10, .y = 10, .w = 30, .h = 30}, -1, &frame));
}

static void test_pending_operand_animation_geometry(void)
{
	const SDL_Rect base = {.x = 10, .y = 20, .w = 30, .h = 20};
	SDL_Rect animated = {0};
	assert(cly_calculate_pending_operand_rect(base, 0.0f, 10, &animated));
	assert(SDL_RectEquals(&animated,
		&(SDL_Rect){.x = 15, .y = 25, .w = 20, .h = 10}));
	assert(cly_calculate_pending_operand_rect(base, 1.0f, 10, &animated));
	assert(SDL_RectEquals(&animated, &base));
	assert(!cly_calculate_pending_operand_rect(base, NAN, 10, &animated));
}

static void test_hit_test_boundaries(void)
{
	SDL_Rect rect = {.x = 10, .y = 20, .w = 30, .h = 40};
	assert(cly_rect_contains_point(rect, 11, 21));
	assert(!cly_rect_contains_point(rect, 10, 21));
	assert(!cly_rect_contains_point(rect, 40, 21));
	assert(!cly_rect_contains_point(rect, 11, 20));
	assert(!cly_rect_contains_point(rect, 11, 60));
	assert(cly_code_line_position_at_y(100, 40, 2, 100) == 0);
	assert(cly_code_line_position_at_y(100, 40, 2, 139) == 0);
	assert(cly_code_line_position_at_y(100, 40, 2, 140) == 1);
	assert(cly_code_line_position_at_y(100, 40, 2, 180) == -1);
}

static void test_rectangle_containment(void)
{
	const SDL_Rect outer = {.x = 10, .y = 20, .w = 30, .h = 40};
	assert(cly_rect_contains_rect(
		outer, (SDL_Rect){.x = 10, .y = 20, .w = 30, .h = 40}));
	assert(cly_rect_contains_rect(
		outer, (SDL_Rect){.x = 11, .y = 21, .w = 29, .h = 39}));
	assert(!cly_rect_contains_rect(
		outer, (SDL_Rect){.x = 9, .y = 20, .w = 10, .h = 10}));
	assert(!cly_rect_contains_rect(
		outer, (SDL_Rect){.x = 10, .y = 20, .w = 31, .h = 10}));
	assert(!cly_rect_contains_rect(
		outer, (SDL_Rect){.x = 10, .y = 20, .w = 0, .h = 10}));
	assert(cly_rect_contains_rect(
		(SDL_Rect){.x = INT_MAX - 10, .y = 0, .w = 20, .h = 10},
		(SDL_Rect){.x = INT_MAX - 5, .y = 1, .w = 10, .h = 8}));
}

static void test_reveal_scroll_ranges(void)
{
	const SDL_Rect viewport = {.x = 0, .y = 100, .w = 200, .h = 100};
	int low = 99;
	int high = 99;
	assert(cly_calculate_reveal_scroll_range(
		viewport, 130, 20, 10, -200, 200, &low, &high));
	assert(low <= 0 && high >= 0);

	assert(cly_calculate_reveal_scroll_range(
		viewport, 250, 20, 10, -200, 200, &low, &high));
	assert(low < 0 && high < 0);
	assert(250 + low >= viewport.y + 10);
	assert(250 + 20 + high <= viewport.y + viewport.h - 10);

	assert(cly_calculate_reveal_scroll_range(
		viewport, 0, 20, 10, -200, 200, &low, &high));
	assert(low > 0 && high > 0);
	assert(low >= viewport.y + 10);
	assert(20 + high <= viewport.y + viewport.h - 10);

	assert(cly_calculate_reveal_scroll_range(
		viewport, 500, 20, 10, -50, 20, &low, &high));
	assert(low == -50 && high == -50);
	assert(low >= -50 && high <= 20);

	SDL_Rect small_viewport = viewport;
	small_viewport.h = 20;
	int target_y = 50;
	assert(cly_calculate_reveal_scroll_range(
		small_viewport, target_y, 30, 8, -200, 200, &low, &high));
	assert(low == high);
	assert(target_y + low == small_viewport.y);

	low = 17;
	high = 23;
	assert(!cly_calculate_reveal_scroll_range(
		viewport, 0, 20, 0, 1, 0, &low, &high));
	assert(low == 17 && high == 23);
	assert(!cly_calculate_reveal_scroll_range(
		(SDL_Rect){.h = 0}, 0, 20, 0, -1, 1, &low, &high));
	assert(low == 17 && high == 23);
	assert(!cly_calculate_reveal_scroll_range(
		viewport, 0, 0, 0, -1, 1, &low, &high));
	assert(low == 17 && high == 23);
	assert(!cly_calculate_reveal_scroll_range(
		viewport, 0, 20, 0, -1, 1, NULL, &high));
	assert(low == 17 && high == 23);
}

int main(void)
{
	test_challenge_frame_clipping();
	test_pending_operand_animation_geometry();
	test_hit_test_boundaries();
	test_rectangle_containment();
	test_reveal_scroll_ranges();
	puts("code layout tests passed");
	return 0;
}
