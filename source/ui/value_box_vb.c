#include "ui/value_box_vb.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

#include "aux.h"
#include "dimensions_dm.h"

static const int VALUE_BOX_WIDTH = 50;
static const int VALUE_BOX_HEIGHT = 40;
static const int VALUE_BOX_TEXT_TOP_PADDING = 3;
static const int VALUE_BOX_TEXT_BOTTOM_PADDING = 1;

SDL_Rect vb_get_size(void)
{
	SDL_Rect size = {
		.x = 0,
		.y = 0,
		.w = VALUE_BOX_WIDTH,
		.h = VALUE_BOX_HEIGHT
	};
	return size;
}

SDL_Rect vb_get_text_size(void)
{
	SDL_Rect size = vb_get_size();
	size.h -= size.h / 10;
	return size;
}

int vb_get_vertical_offset(void)
{
	return vb_get_size().h / 4;
}

static bool get_text_content_rect(SDL_Rect box, SDL_Rect *content)
{
	int64_t content_y = (int64_t)box.y + VALUE_BOX_TEXT_TOP_PADDING;
	int64_t content_height = (int64_t)box.h -
		VALUE_BOX_TEXT_TOP_PADDING - VALUE_BOX_TEXT_BOTTOM_PADDING;
	if (content == NULL || box.w <= 0 || content_height <= 0 ||
	    content_y > INT_MAX || content_y < INT_MIN) {
		return false;
	}

	*content = (SDL_Rect){
		.x = box.x,
		.y = (int)content_y,
		.w = box.w,
		.h = (int)content_height
	};
	return true;
}

static bool get_fitted_text_rect(SDL_Rect content, texture_t *texture,
								 SDL_Rect *destination, bool *fit_by_width)
{
	if (texture == NULL || texture->w <= 0 || texture->h <= 0 ||
	    destination == NULL || fit_by_width == NULL ||
	    content.w <= 0 || content.h <= 0) {
		return false;
	}

	SDL_Rect normal_text_size = vb_get_text_size();
	int maximum_height = normal_text_size.h < content.h
		? normal_text_size.h
		: content.h;
	if (maximum_height <= 0) {
		return false;
	}

	int fitted_width = ax_get_texture_w_fit_h(maximum_height, texture);
	int fitted_height = maximum_height;
	*fit_by_width = fitted_width > content.w;
	if (*fit_by_width) {
		fitted_width = content.w;
		fitted_height = ax_get_texture_h_fit_w(fitted_width, texture);
	}
	if (fitted_width <= 0 || fitted_height <= 0 ||
	    fitted_width > content.w || fitted_height > content.h) {
		return false;
	}

	int64_t destination_x = (int64_t)content.x +
		((int64_t)content.w - fitted_width) / 2;
	int64_t destination_y = (int64_t)content.y +
		((int64_t)content.h - fitted_height) / 2;
	if (destination_x > INT_MAX || destination_x < INT_MIN ||
	    destination_y > INT_MAX || destination_y < INT_MIN) {
		return false;
	}

	*destination = (SDL_Rect){
		.x = (int)destination_x,
		.y = (int)destination_y,
		.w = fitted_width,
		.h = fitted_height
	};
	return true;
}

static void copy_value_contents(vb_value_box_t *dst, int value, int type,
								bool visible_box)
{
	dst->value = value;
	dst->type = type;
	dst->visible_box = visible_box;
	dw_free_texture(dst->t);
	char *number = ax_number_to_string(value);
	dst->t = dw_create_text_tex(number, C_WHITE);
	free(number);
}

void vb_copy(vb_value_box_t *dst, vb_value_box_t src, bool copy_position)
{
	copy_value_contents(dst, src.value, src.type, src.visible_box);
	if (copy_position) {
		dst->box = src.box;
	}
}

static int clamp_coordinate(int64_t coordinate)
{
	if (coordinate > INT_MAX) {
		return INT_MAX;
	}
	if (coordinate < INT_MIN) {
		return INT_MIN;
	}
	return (int)coordinate;
}

void vb_copy_for_transport(vb_value_box_t *dst, const vb_value_box_t *src)
{
	if (dst == NULL || src == NULL) {
		return;
	}

	SDL_Rect source_box = src->box;
	SDL_Rect standard_size = vb_get_size();
	vb_copy(dst, *src, false);
	dst->box = (SDL_Rect){
		.x = clamp_coordinate((int64_t)source_box.x +
			((int64_t)source_box.w - standard_size.w) / 2),
		.y = clamp_coordinate((int64_t)source_box.y +
			((int64_t)source_box.h - standard_size.h) / 2),
		.w = standard_size.w,
		.h = standard_size.h
	};
}

void vb_draw(vb_value_box_t *box, SDL_Color color)
{
	if (box == NULL) {
		return;
	}

	dw_draw_filled_rectangle_with_outline(box->box, C_BLACK, color, 2);

	if (box->t == NULL) {
		return;
	}

	SDL_Rect content;
	SDL_Rect destination;
	bool fit_by_width;
	if (!get_text_content_rect(box->box, &content) ||
	    !get_fitted_text_rect(content, box->t, &destination, &fit_by_width)) {
		return;
	}
	if (fit_by_width) {
		(void)dw_draw_texture_fits_width(destination, box->t);
	} else {
		(void)dw_draw_texture_fit_h(destination, box->t);
	}
}
