#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

#include "ui/value_box_vb.h"

SDL_Color C_WHITE = {255, 255, 255, 255};
SDL_Color C_BLACK = {0, 0, 0, 255};

static int g_outline_draw_count;
static int g_text_draw_count;
static int g_fit_height_draw_count;
static int g_fit_width_draw_count;
static int g_width_measure_count;
static int g_height_measure_count;
static SDL_Rect g_outline_rect;
static SDL_Rect g_text_rect;

char *ax_number_to_string(int value)
{
	(void)value;
	return NULL;
}

texture_t *dw_create_text_tex(const char *text, SDL_Color color)
{
	(void)text;
	(void)color;
	return NULL;
}

void dw_free_texture(texture_t *texture)
{
	(void)texture;
}

int ax_get_texture_w_fit_h(int height, texture_t *texture)
{
	assert(height > 0 && texture != NULL);
	assert(texture->w > 0 && texture->h > 0);
	g_width_measure_count++;
	return (int)((int64_t)texture->w * height / texture->h);
}

int ax_get_texture_h_fit_w(int width, texture_t *texture)
{
	assert(width > 0 && texture != NULL);
	assert(texture->w > 0 && texture->h > 0);
	g_height_measure_count++;
	return (int)((int64_t)texture->h * width / texture->w);
}

void dw_draw_filled_rectangle_with_outline(SDL_Rect rect, SDL_Color fill,
	                                      SDL_Color outline, int thickness)
{
	(void)fill;
	(void)outline;
	assert(thickness == 2);
	g_outline_rect = rect;
	g_outline_draw_count++;
}

int dw_draw_texture_fit_h(SDL_Rect rect, texture_t *texture)
{
	assert(rect.h > 0 && texture != NULL);
	g_text_rect = (SDL_Rect){
		.x = rect.x,
		.y = rect.y,
		.w = (int)((int64_t)texture->w * rect.h / texture->h),
		.h = rect.h
	};
	g_text_draw_count++;
	g_fit_height_draw_count++;
	return 0;
}

int dw_draw_texture_fits_width(SDL_Rect rect, texture_t *texture)
{
	assert(rect.w > 0 && texture != NULL);
	g_text_rect = (SDL_Rect){
		.x = rect.x,
		.y = rect.y,
		.w = rect.w,
		.h = (int)((int64_t)texture->h * rect.w / texture->w)
	};
	g_text_draw_count++;
	g_fit_width_draw_count++;
	return 0;
}

static SDL_Rect get_expected_content(SDL_Rect box)
{
	return (SDL_Rect){
		.x = box.x,
		.y = box.y + 3,
		.w = box.w,
		.h = box.h - 4
	};
}

static void assert_fitted(SDL_Rect box, texture_t *texture,
	                      int expected_draw_by_width)
{
	SDL_Rect content = get_expected_content(box);
	assert(g_text_draw_count == 1);
	assert(g_fit_width_draw_count == expected_draw_by_width);
	assert(g_fit_height_draw_count == 1 - expected_draw_by_width);
	assert(g_text_rect.w > 0 && g_text_rect.h > 0);
	assert(g_text_rect.x >= content.x && g_text_rect.y >= content.y);
	assert((int64_t)g_text_rect.x + g_text_rect.w <=
	       (int64_t)content.x + content.w);
	assert((int64_t)g_text_rect.y + g_text_rect.h <=
	       (int64_t)content.y + content.h);

	int64_t content_center_x = (int64_t)2 * content.x + content.w;
	int64_t content_center_y = (int64_t)2 * content.y + content.h;
	int64_t text_center_x = (int64_t)2 * g_text_rect.x + g_text_rect.w;
	int64_t text_center_y = (int64_t)2 * g_text_rect.y + g_text_rect.h;
	assert(llabs(content_center_x - text_center_x) <= 1);
	assert(llabs(content_center_y - text_center_y) <= 1);

	int64_t aspect_error = llabs((int64_t)g_text_rect.w * texture->h -
	                             (int64_t)g_text_rect.h * texture->w);
	assert(aspect_error <= texture->w || aspect_error <= texture->h);
}

static void reset_draw_counts(void)
{
	g_outline_draw_count = 0;
	g_text_draw_count = 0;
	g_fit_height_draw_count = 0;
	g_fit_width_draw_count = 0;
	g_width_measure_count = 0;
	g_height_measure_count = 0;
}

static void test_value_that_fits_at_normal_height(void)
{
	texture_t texture = {.w = 16, .h = 12};
	SDL_Rect box_rect = {.x = 40, .y = 60, .w = 50, .h = 40};
	vb_value_box_t box = {.value = 42, .box = box_rect, .t = &texture};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);

	assert(g_outline_draw_count == 1);
	assert(g_outline_rect.x == box_rect.x && g_outline_rect.y == box_rect.y);
	assert(g_outline_rect.w == box_rect.w && g_outline_rect.h == box_rect.h);
	assert_fitted(box_rect, &texture, 0);
	assert(g_text_rect.h == vb_get_text_size().h);
	assert(g_text_rect.w == 48);
	assert(g_width_measure_count == 1 && g_height_measure_count == 0);
	assert(box.value == 42);
}

static void test_wide_three_digit_value_fits_width(void)
{
	texture_t texture = {.w = 68, .h = 12};
	SDL_Rect box_rect = {.x = 100, .y = 200, .w = 50, .h = 40};
	vb_value_box_t box = {.value = 370, .box = box_rect, .t = &texture};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);

	assert_fitted(box_rect, &texture, 1);
	assert(g_text_rect.w == 50);
	assert(g_text_rect.h < vb_get_text_size().h);
	assert(g_width_measure_count == 1 && g_height_measure_count == 1);
	assert(box.value == 370);
}

static void test_wide_signed_value_fits_width(void)
{
	texture_t texture = {.w = 130, .h = 12};
	SDL_Rect box_rect = {.x = 20, .y = 30, .w = 50, .h = 40};
	vb_value_box_t box = {.value = INT_MIN, .box = box_rect, .t = &texture};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);

	assert_fitted(box_rect, &texture, 1);
	assert(g_text_rect.w == 50);
	assert(g_text_rect.h < vb_get_text_size().h);
	assert(g_width_measure_count == 1 && g_height_measure_count == 1);
	assert(box.value == INT_MIN);
}

static void test_noncanonical_box_uses_its_dimensions(void)
{
	texture_t texture = {.w = 160, .h = 12};
	SDL_Rect box_rect = {.x = 400, .y = 300, .w = 80, .h = 50};
	vb_value_box_t box = {.value = -1000, .box = box_rect, .t = &texture};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);

	assert_fitted(box_rect, &texture, 1);
	assert(g_text_rect.w == 80);
	assert(g_text_rect.h == 6);
	assert(g_text_rect.w != vb_get_size().w);
}

static void test_tall_narrow_texture_retains_normal_height(void)
{
	texture_t texture = {.w = 4, .h = 20};
	SDL_Rect box_rect = {.x = 0, .y = 0, .w = 50, .h = 40};
	vb_value_box_t box = {.box = box_rect, .t = &texture};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);

	assert_fitted(box_rect, &texture, 0);
	assert(g_text_rect.h == vb_get_text_size().h);
	assert(g_text_rect.w == 7);
}

static void test_null_texture_and_degenerate_boxes_draw_no_text(void)
{
	vb_value_box_t box = {
		.box = {.x = 10, .y = 20, .w = 50, .h = 40},
		.t = NULL
	};
	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 0 && g_height_measure_count == 0);

	box.t = &(texture_t){.w = 10, .h = 10};
	box.box = (SDL_Rect){.x = 0, .y = 0, .w = 50, .h = 4};
	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 0 && g_height_measure_count == 0);

	box.box = (SDL_Rect){.x = 0, .y = 0, .w = 0, .h = 40};
	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 0 && g_height_measure_count == 0);

	box.box = (SDL_Rect){.x = 0, .y = 0, .w = 50, .h = 40};
	box.t->w = 0;
	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 0 && g_height_measure_count == 0);
}

static void test_unrepresentable_destination_coordinates_skip_text(void)
{
	texture_t texture = {.w = 130, .h = 12};
	vb_value_box_t box = {
		.box = {.x = 0, .y = INT_MAX - 3, .w = 50, .h = 40},
		.t = &texture
	};

	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 1 && g_height_measure_count == 1);

	texture = (texture_t){.w = 16, .h = 12};
	box.box = (SDL_Rect){.x = INT_MAX, .y = 0, .w = 50, .h = 40};
	reset_draw_counts();
	vb_draw(&box, C_WHITE);
	assert(g_outline_draw_count == 1 && g_text_draw_count == 0);
	assert(g_width_measure_count == 1 && g_height_measure_count == 0);
}

int main(void)
{
	test_value_that_fits_at_normal_height();
	test_wide_three_digit_value_fits_width();
	test_wide_signed_value_fits_width();
	test_noncanonical_box_uses_its_dimensions();
	test_tall_narrow_texture_retains_normal_height();
	test_null_texture_and_degenerate_boxes_draw_no_text();
	test_unrepresentable_destination_coordinates_skip_text();
	reset_draw_counts();
	vb_draw(NULL, C_WHITE);
	assert(g_outline_draw_count == 0 && g_text_draw_count == 0);
	return 0;
}
