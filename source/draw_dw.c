#include "draw_dw.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <stdbool.h>
#include "sdl_config.h"
#include "aux.h"
#include "dimensions_dm.h"
#include "ui/ui_metrics_um.h"
#include "utf8_u8.h"

/* Shared pixel-space range for renderer and UI animation effects. */
static const int ANIMATION_LIMIT = 15;
static const int ANIMATION_STEP = 1;

int dw_get_animation_limit(void)
{
	return ANIMATION_LIMIT;
}

int dw_get_animation_step(void)
{
	return ANIMATION_STEP;
}

SDL_Color C_BLACK         = {0, 0, 0, 255};
SDL_Color C_RED           = {255, 0, 0, 255};
SDL_Color C_BLUE          = {0, 0, 255, 255};
SDL_Color C_ORANGE        = {0xF8, 0x71, 0x3A, 255};
SDL_Color C_CYAN          = {0, 255, 255, 255};
SDL_Color C_YELLOW        = {255, 255, 0, 255};
SDL_Color C_MAGENTA       = {255, 0, 255, 255};
SDL_Color C_GREEN         = {0, 255, 0, 255};
//SDL_Color C_TERMINAL_GREEN = {72, 190, 105, 255};
SDL_Color C_TERMINAL_GREEN = { 80, 255, 120, 255 };
SDL_Color C_WHITE         = {255, 255, 255, 255};
SDL_Color C_VERYLIGHTGREY = {234, 234, 234, 255};
SDL_Color C_LIGHTGREY     = {224, 224, 224, 255};
SDL_Color C_SILVERGREY    = {192, 192, 192, 255};
SDL_Color C_GREY          = {127, 127, 127, 255};
SDL_Color C_SHADOWGREY    = {92, 92, 92, 255};
SDL_Color C_CHARCOALGREY  = {74, 74, 74, 255};
SDL_Color C_DIMGREY       = {64, 64, 64, 255};
SDL_Color C_DARKGRAPHITE  = {40, 40, 40, 255};
SDL_Color C_DARKGREY      = {31, 31, 31, 255};
SDL_Color C_SOFTBLACK     = {20, 20, 20, 255};
SDL_Color C_NEARBLACK     = {16, 16, 16, 255};
SDL_Color C_AMBER         = {0xFF, 0xBF, 0x00, 255};
SDL_Color C_SUCCESS_GREEN = {64, 200, 96, 255};
SDL_Color C_FAILURE_RED   = {232, 80, 80, 255};

texture_t *g_arrow = NULL;

static Uint32 IFACE_BOX_BIG_W = 420;
static Uint32 IFACE_BOX_BIG_H = 330;

const Uint32        IFACE_FILLED_OFS    = 10; // Used for Interface Messages
const Uint32        IFACE_INNER_BORDER  = 4;  // Used for Interface Messages
static const Uint32 IFACE_HEADER_BOX_H  = 50;
static const Uint32 IFACE_HEADER_TEXT_H = 30;

static int      get_ofs_iface_inner_border(void);
static int      get_h_iface_header(void);
static SDL_Rect get_iface_box_big_wh(void);
static int      get_iface_content_side_inset(void);
static int      get_iface_content_header_space(void);
static int      get_iface_content_vertical_chrome(void);
SDL_Rect dw_get_iface_header_box(SDL_Rect b);
static void     draw_status_symbol(SDL_Rect box, bool success);

static void set_draw_color(SDL_Color color)
{
	SDL_SetRenderDrawColor(g_renderer, color.r, color.g, color.b, color.a);
}

static void fill_rect(SDL_Rect rect, SDL_Color color)
{
	if (rect.w <= 0 || rect.h <= 0) {
		return;
	}
	set_draw_color(color);
	SDL_RenderFillRect(g_renderer, &rect);
}

static void fill_rect_f(SDL_FRect rect, SDL_Color color)
{
	if (rect.w <= 0.0f || rect.h <= 0.0f) {
		return;
	}
	set_draw_color(color);
	SDL_RenderFillRectF(g_renderer, &rect);
}

static SDL_Rect inset_rect_from_edges(SDL_Rect rect, const SDL_Rect edges[4])
{
	int left = edges[3].w;
	int top = edges[0].h;
	int right = edges[1].w;
	int bottom = edges[2].h;
	return (SDL_Rect){
		.x = rect.x + left,
		.y = rect.y + top,
		.w = rect.w - left - right,
		.h = rect.h - top - bottom
	};
}

static bool calculate_rect_outline_edges(SDL_Rect rect, int thickness,
	                                     SDL_Rect edges[4])
{
	if (edges == NULL || rect.w <= 0 || rect.h <= 0 || thickness <= 0) {
		return false;
	}
	int64_t right_exclusive = (int64_t)rect.x + rect.w;
	int64_t bottom_exclusive = (int64_t)rect.y + rect.h;
	if (right_exclusive > (int64_t)INT_MAX + 1 ||
	    bottom_exclusive > (int64_t)INT_MAX + 1) {
		return false;
	}
	int max_thickness = rect.w < rect.h ? rect.w : rect.h;
	max_thickness = max_thickness / 2 + max_thickness % 2;
	if (thickness > max_thickness) {
		thickness = max_thickness;
	}
	int left = thickness < rect.w ? thickness : rect.w;
	int right = thickness < rect.w - left ? thickness : rect.w - left;
	int top = thickness < rect.h ? thickness : rect.h;
	int bottom = thickness < rect.h - top ? thickness : rect.h - top;
	int inner_height = rect.h - top - bottom;
	int64_t right_x = right_exclusive - right;
	int64_t bottom_y = bottom_exclusive - bottom;
	if ((right > 0 && inner_height > 0 &&
	     (right_x < INT_MIN || right_x > INT_MAX)) ||
	    (bottom > 0 && (bottom_y < INT_MIN || bottom_y > INT_MAX))) {
		return false;
	}
	edges[0] = (SDL_Rect){.x = rect.x, .y = rect.y, .w = rect.w, .h = top};
	edges[1] = right > 0 && inner_height > 0 ?
	           (SDL_Rect){.x = (int)right_x, .y = rect.y + top,
	                      .w = right, .h = inner_height} :
	           (SDL_Rect){.x = rect.x, .y = rect.y};
	edges[2] = bottom > 0 ?
	           (SDL_Rect){.x = rect.x, .y = (int)bottom_y,
	                      .w = rect.w, .h = bottom} :
	           (SDL_Rect){.x = rect.x, .y = rect.y};
	edges[3] = left > 0 && inner_height > 0 ?
	           (SDL_Rect){.x = rect.x, .y = rect.y + top,
	                      .w = left, .h = inner_height} :
	           (SDL_Rect){.x = rect.x, .y = rect.y};
	return true;
}

/* Function: tx_get_iface_box_big_wh
 * -----------------------------------------------------------------------------
 * Return the width and heigth value of the text box
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the dimension of the object
 */
static SDL_Rect get_iface_box_big_wh(void)
{
	SDL_Rect b;
	b.w = IFACE_BOX_BIG_W;
	b.h = IFACE_BOX_BIG_H;
	b.x = 0;
	b.y = 0;
	return b;
}
/* Function: dw_get_iface_big_lower_box
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the object
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
SDL_Rect dw_get_iface_big_lower_box(void)
{
	SDL_Rect wh = get_iface_box_big_wh();
	SDL_Rect b;
	b.w = wh.w;
	b.h = wh.h;
	b.x = dm_get_logical_width() / 2 - b.w / 2;
	b.y = dm_get_logical_height() - b.h - dw_get_ofs_iface_filled_border();
	return b;
}

/* Function: dw_get_iface_big_center_box
 * -----------------------------------------------------------------------------
 * Returns the box of the center screen for menus
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
SDL_Rect dw_get_iface_big_center_box(void)
{
	SDL_Rect wh = get_iface_box_big_wh();
	SDL_Rect b = {0};
	if (!dw_get_iface_centered_box((int)wh.w, (int)wh.h, &b)) {
		SDL_Log("Could not center the standard interface box on the logical canvas");
	}
	return b;
}

bool dw_get_iface_centered_box(int width, int height, SDL_Rect *box)
{
	if (box == NULL) {
		return false;
	}

	int canvas_width = dm_get_logical_width();
	int canvas_height = dm_get_logical_height();
	if (width <= 0 || height <= 0 || canvas_width <= 0 ||
	    canvas_height <= 0 || width > canvas_width ||
	    height > canvas_height) {
		return false;
	}

	*box = (SDL_Rect){
		.x = (canvas_width - width) / 2,
		.y = (canvas_height - height) / 2,
		.w = width,
		.h = height
	};
	return true;
}

SDL_Rect dw_get_iface_header_box(SDL_Rect b)
{
	int offset = dw_get_ofs_iface_filled_border();
	int inner_border = get_ofs_iface_inner_border();
	SDL_Rect header_box = ax_pad_rectangle(b, offset, true);
	header_box = ax_pad_rectangle(header_box, inner_border, true);
	header_box = ax_pad_rectangle(header_box, inner_border, true);
	header_box.h = get_h_iface_header();
	return header_box;
}

bool dw_get_iface_header_text_rect(
	SDL_Rect b, texture_t *header, SDL_Rect *text_rect)
{
	if (header == NULL || header->w <= 0 || header->h <= 0 ||
	    text_rect == NULL) {
		return false;
	}
	SDL_Rect header_box = dw_get_iface_header_box(b);
	int text_h = dw_get_h_iface_header_txt();
	if (header_box.w <= 0 || header_box.h <= 0 || text_h <= 0) {
		return false;
	}
	int text_w = ax_get_texture_w_fit_h(text_h, header);
	while (text_w > header_box.w && text_h > 1) {
		text_h--;
		text_w = ax_get_texture_w_fit_h(text_h, header);
	}
	if (text_w <= 0 || text_w > header_box.w || text_h > header_box.h) {
		return false;
	}
	*text_rect = (SDL_Rect){
		.x = header_box.x + (header_box.w - text_w) / 2,
		.y = header_box.y + (header_box.h - text_h) / 2,
		.w = text_w,
		.h = text_h
	};
	return true;
}

/* Function: dw_get_ofs_iface_filled_border
 * -----------------------------------------------------------------------------
 *	Returns the interface filled border used for messages.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	The offset that will be use of the rectangle padding of the interface
 */
int dw_get_ofs_iface_filled_border(void)
{
	return IFACE_FILLED_OFS;
}

/* Function: get_get_h_iface_header_txt
 * -----------------------------------------------------------------------------
 *	Returns the height of the iface header_text
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	The height of the iface header text
 */
int dw_get_h_iface_header_txt(void) { return IFACE_HEADER_TEXT_H; }

/* Function: get_ofs_iface_filled_border
 * -----------------------------------------------------------------------------
 *	Returns the interface filled border used for messages.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	The offset that will be use of the rectangle padding of the interface
 */
static int get_ofs_iface_inner_border(void)
{
	return IFACE_INNER_BORDER;
}

/* Function: get_h_iface_title
 * -----------------------------------------------------------------------------
 *	Returns the height for the iface title
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	The height of the title
 */
static int get_h_iface_header(void) { return IFACE_HEADER_BOX_H; }

static int get_iface_content_side_inset(void)
{
	return dw_get_ofs_iface_filled_border() +
	       3 * get_ofs_iface_inner_border();
}

static int get_iface_content_header_space(void)
{
	return get_h_iface_header() + get_ofs_iface_inner_border();
}

static int get_iface_content_vertical_chrome(void)
{
	return 2 * get_iface_content_side_inset() +
	       get_iface_content_header_space();
}

bool dw_get_iface_outer_height_for_content(int content_height,
	                                      int *outer_height)
{
	if (outer_height == NULL || content_height <= 0) {
		return false;
	}

	int vertical_chrome = get_iface_content_vertical_chrome();
	if (content_height > INT_MAX - vertical_chrome) {
		return false;
	}

	*outer_height = content_height + vertical_chrome;
	return true;
}

/* Function: dw_set_array_texture_color_mod
 * -----------------------------------------------------------------------------
 *	Set the texture color according to a color
 *
 * Arguments:
 *	t: texture;
 *  c: color
 *
 * Return:
 *	Void.
 */
void dw_set_array_texture_color_mod(texture_array_t *t, SDL_Color c)
{
	for (int i = 0; i < t->size; i++) {
		SDL_SetTextureColorMod(t->t[i]->texture, c.r, c.g, c.b);
	}
}

/* Function: dw_set_texture_color_mod
 * -----------------------------------------------------------------------------
 *	Set the texture color according to a color
 *
 * Arguments:
 *	t: texture;
 *  c: color
 *
 * Return:
 *	Void.
 */
void dw_set_texture_color_mod(texture_t *t, SDL_Color c)
{
	SDL_SetTextureColorMod(t->texture, c.r, c.g, c.b);
}

/* Function: dw_draw_inner_shadow_lines
 * -----------------------------------------------------------------------------
 * Draws a rectangle of inner shadow lines and two colors
 *
 * Arguments:
 *	r: The box where the rectangle will be drawn
 * 	top_left: The color for the top left lines
 * 	bottom_right: The color of the bottom right lines
 *
 * Return:
 *	Void.
 */
void dw_draw_inner_shadow_lines(SDL_Rect r, SDL_Color top_left,
                                SDL_Color bottom_right)
{
	SDL_SetRenderDrawColor(g_renderer, top_left.r, top_left.g, top_left.b, 255);
	SDL_RenderDrawLine(g_renderer, r.x, r.y, r.x + r.w - 1, r.y);
	SDL_RenderDrawLine(g_renderer, r.x, r.y, r.x, r.y + r.h - 1);
	SDL_SetRenderDrawColor(g_renderer, bottom_right.r, bottom_right.g,
	                       bottom_right.b, 255);
	SDL_RenderDrawLine(g_renderer, r.x + r.w - 1, r.y, r.x + r.w - 1,
	                   r.y + r.h - 1);
	SDL_RenderDrawLine(g_renderer, r.x, r.y + r.h - 1, r.x + r.w - 1,
	                   r.y + r.h - 1);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

/* Function: dw_draw_thick_rect
 * -----------------------------------------------------------------------------
 * Draws a rectangle with a given thickness
 *
 * Arguments:
 *	b: The box where the rectangle will be drawn
 * 	w: The width of the rectangle line
 * 	c: The color of the line of the rectangle
 *
 * Return:
 *	Void.
 */
void dw_draw_thick_rect(SDL_Rect b, int w, SDL_Color c)
{
	dw_draw_filled_rectangle_with_outline(b, C_BLACK, c, w);
}

/* Function: dw_get_iface_content_box
 * -----------------------------------------------------------------------------
 * Returns the content box available for use of an iface_box
 *
 * Arguments:
 *	b: The whole box of the iface box
 *
 * Return:
 *	Void.
 */
SDL_Rect dw_get_iface_content_box(SDL_Rect b)
{
	int side_inset = get_iface_content_side_inset();
	int header_space = get_iface_content_header_space();
	return (SDL_Rect){
		.x = b.x + side_inset,
		.y = b.y + side_inset + header_space,
		.w = b.w - 2 * side_inset,
		.h = b.h - get_iface_content_vertical_chrome()
	};
}

/* Function: dw_draw_iface_box
 * -----------------------------------------------------------------------------
 * Drawns an interface box with the assigned colors
 *
 * Arguments:
 *	b: The box where the rectangle will be drawn
 *
 * Return:
 *	Void.
 */
void dw_draw_iface_box(SDL_Rect b, texture_t *header)
{
	dw_draw_filled_rectangle_with_outline(b, C_GREY, C_DARKGREY, 2);

	int      offset       = dw_get_ofs_iface_filled_border();
	SDL_Rect in           = ax_pad_rectangle(b, offset, true);
	int      inner_border = get_ofs_iface_inner_border();
	dw_draw_thick_rect(in, inner_border, C_SOFTBLACK);

	in = ax_pad_rectangle(in, inner_border, true);
	dw_draw_thick_rect(in, inner_border, C_CHARCOALGREY);

	in = ax_pad_rectangle(in, inner_border, true);
	dw_draw_thick_rect(in, inner_border, C_SOFTBLACK);

	SDL_Rect header_box = dw_get_iface_header_box(b);

	in = ax_pad_rectangle(in, inner_border, true);

	//	dw_draw_filled_rectangle(in, C_DARKGRAPHITE, C_DARKGRAPHITE);//
	// INNER_REC
	dw_draw_filled_rectangle(dw_get_iface_content_box(b), C_DARKGRAPHITE,
	                         C_DARKGRAPHITE);
	dw_draw_filled_rectangle(header_box, C_SOFTBLACK, C_SOFTBLACK);

	// upper title-header section
	SDL_Rect header_bar = header_box;
	header_bar.y += header_box.h;
	header_bar.h = inner_border;

	// lower bars
	dw_draw_filled_rectangle(header_bar, C_CHARCOALGREY, C_CHARCOALGREY);
	header_bar.y += inner_border;
	dw_draw_filled_rectangle(header_bar, C_SOFTBLACK, C_SOFTBLACK);

	if (header != NULL) {
		SDL_Rect header_text;
		if (dw_get_iface_header_text_rect(b, header, &header_text)) {
			dw_draw_texture_fit_h(header_text, header);
		}
	}
}

void dw_draw_iface_box_with_status(SDL_Rect b, texture_t *header,
                                   bool success)
{
	assert(header != NULL && "The result header texture cannot be NULL");
	dw_draw_iface_box(b, NULL);

	SDL_Rect header_box = dw_get_iface_header_box(b);
	int text_h = dw_get_h_iface_header_txt();
	int text_w = ax_get_texture_w_fit_h(text_h, header);
	int icon_size = 28;
	int gap = 10;
	int group_w = icon_size + gap + text_w;
	int max_text_w = header_box.w - icon_size - gap;
	if (text_w > max_text_w) {
		text_h = text_h * max_text_w / text_w;
		text_w = max_text_w;
		group_w = icon_size + gap + text_w;
	}

	int group_x = header_box.x + (header_box.w - group_w) / 2;
	SDL_Rect icon_box = {
		.x = group_x,
		.y = header_box.y + (header_box.h - icon_size) / 2,
		.w = icon_size,
		.h = icon_size
	};
	SDL_Rect text_box = {
		.x = group_x + icon_size + gap,
		.y = header_box.y + (header_box.h - text_h) / 2,
		.w = text_w,
		.h = text_h
	};

	draw_status_symbol(icon_box, success);
	dw_draw_texture_fit_h(text_box, header);
}

static void draw_status_symbol(SDL_Rect box, bool success)
{
	Uint8 old_r, old_g, old_b, old_a;
	SDL_GetRenderDrawColor(g_renderer, &old_r, &old_g, &old_b, &old_a);
	SDL_Color color = success ? C_SUCCESS_GREEN : C_FAILURE_RED;
	SDL_SetRenderDrawColor(g_renderer, color.r, color.g, color.b, color.a);

	int thickness = 4;
	int inset = 4;
	if (success) {
		int x1 = box.x + inset;
		int y1 = box.y + box.h / 2;
		int x2 = box.x + box.w * 2 / 5;
		int y2 = box.y + box.h - inset;
		int x3 = box.x + box.w - inset;
		int y3 = box.y + inset;
		for (int offset = 0; offset < thickness; offset++) {
			SDL_RenderDrawLine(g_renderer, x1, y1 + offset, x2, y2 + offset);
			SDL_RenderDrawLine(g_renderer, x2, y2 + offset, x3, y3 + offset);
		}
	} else {
		int left = box.x + inset;
		int right = box.x + box.w - inset;
		int top = box.y + inset;
		int bottom = box.y + box.h - inset;
		for (int offset = 0; offset < thickness; offset++) {
			SDL_RenderDrawLine(g_renderer, left + offset, top, right + offset,
			                   bottom);
			SDL_RenderDrawLine(g_renderer, right - offset, top, left - offset,
			                   bottom);
		}
	}

	SDL_SetRenderDrawColor(g_renderer, old_r, old_g, old_b, old_a);
}

/* Function: dw_draw_rotated_texture_fits_height
 * -----------------------------------------------------------------------------
 * Draws a texture that scales correctly to a given height, it has the
 * transform capabilities of rotating the texture from the center to a given
 * angle
 *
 * Arguments:
 *	x: position x of the texture.
 *	y: position y of the texture.
 *	h: height to which the texture will be scaled proporcionally.
 *	angle: angle to which the texture will be rotated to.
 *	t: texture object that is going to be drawn.
 *
 * Return:
 *	SUCCESS or FAIL
 */
void dw_draw_rotated_texture_fits_h(int x, int y, int h, double angle,
                                    texture_t *t)
{
	assert(h >= 0 && "The height value is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");

	// The scaling of the image resolution
	float w = (float)(t->w * h) / t->h;

	SDL_Rect d;

	d.x = x;
	d.y = y;
	d.w = (int)w;
	d.h = h;

	SDL_Point        center = {d.w / 2, d.h / 2};
	SDL_RendererFlip flip   = SDL_FLIP_NONE;

	if (SDL_RenderCopyEx(g_renderer, t->texture, NULL, &d, angle, &center,
	                     flip) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
	}
}

/* Function: dw_draw_texture_fit_h
 * -----------------------------------------------------------------------------
 * Draws a texture scaling it correctly to a given height
 *
 * Arguments:
 *	r: rectangle position of the texture, height value will be used
 *	t: texture object that is going to be drawn.
 *
 * Return:
 *	SUCCESS or FAIL
 */
int dw_draw_texture_fit_h(SDL_Rect r, texture_t *t)
{
	assert(r.h > 0 && "The height value is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");

	// The scaling of the image resolution
	float w = (float)(t->w * r.h) / t->h;

	SDL_Rect d;

	d.x = r.x;
	d.y = r.y;
	d.w = (int)w;
	d.h = r.h;

	if (SDL_RenderCopy(g_renderer, t->texture, NULL, &d) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
		return FAIL;
	}
	return SUCCESS;
}

int dw_draw_texture_fit_h_f(SDL_FRect r, texture_t *t)
{
	assert(r.h > 0 && "The height value is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");

	r.w = (float)(t->w * r.h) / t->h;
	if (SDL_RenderCopyF(g_renderer, t->texture, NULL, &r) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
		return FAIL;
	}
	return SUCCESS;
}

int dw_draw_texture_rect_f(SDL_FRect r, texture_t *t)
{
	assert(r.w > 0.0f && r.h > 0.0f && "Texture destination is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");
	if (SDL_RenderCopyF(g_renderer, t->texture, NULL, &r) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
		return FAIL;
	}
	return SUCCESS;
}

/* Function: dw_draw_texture_fit_h
 * -----------------------------------------------------------------------------
 * Draws a texture scaling it correctly to a given height
 *
 * Arguments:
 *	r: rectangle position of the texture, height value will be used
 *	t: texture object that is going to be drawn.
 *
 * Return:
 *	SUCCESS or FAIL
 */
int dw_draw_texture_center_fit_h(SDL_Rect r, texture_t *t)
{
	assert(r.h > 0 && "The height value is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");

	// The scaling of the image resolution
	float w = (float)(t->w * r.h) / t->h;

	SDL_Rect d;

	d.x = r.x + r.w / 2 - (int)w / 2;
	d.y = r.y;
	d.w = (int)w;
	d.h = r.h;

	if (SDL_RenderCopy(g_renderer, t->texture, NULL, &d) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
		return FAIL;
	}
	return SUCCESS;
}

/* Function: dw_draw_texture_fits_width
 * -----------------------------------------------------------------------------
 * Draws a texture scaling it correctly to a given height
 *
 * Arguments:
 *	r: rectangle position of the texture, width value will be used
 *	t: texture object that is going to be drawn.
 *
 * Return:
 *	SUCCESS or FAIL
 */
int dw_draw_texture_fits_width(SDL_Rect r, texture_t *t)
{
	assert(r.w > 0 && "The width value is invalid");
	assert(t != NULL && "The texture pointer cannot be NULL");

	// The scaling of the image resolution
	float h = (float)(t->h * r.w) / t->w;

	SDL_Rect d;

	d.x = r.x;
	d.y = r.y;
	d.w = r.w;
	d.h = (int)h;

	if (SDL_RenderCopy(g_renderer, t->texture, NULL, &d) < 0) {
		printf("Texture could not be copied SDL_Error: %s\n", SDL_GetError());
		return FAIL;
	}
	return SUCCESS;
}

/* Function: dw_load_texture
 * ----------------------------------------
 * This function receives as an argument the path of the texture
 * to be loaded and returns the pointer to the loaded texture.
 *
 * Arguments:
 *	Path to the img file.
 *
 * Return:
 * 	Pointer to the texture object.
 */
texture_t *dw_load_texture(const char *path)
{
	char resource_path[512];
	assert(path != NULL && "The path pointer can't be NULL");
	ax_get_resource_path(resource_path, sizeof(resource_path), "img/stop.png");

	int          width, height, access;
	unsigned int format;

	texture_t   *new_texture    = (texture_t *)malloc(sizeof(texture_t));
	SDL_Texture *loaded_texture = NULL;

	SDL_Surface *loaded_surface = IMG_Load(path);

	if (loaded_surface == NULL) {
		printf("Unable to create texture from %s!, Error: %s\n", path,
		       SDL_GetError());
	} else {
		loaded_texture =
		    SDL_CreateTextureFromSurface(g_renderer, loaded_surface);
		if (loaded_texture == NULL) {
			printf("Unable to create texture from %s!, Error: %s\n", path,
			       SDL_GetError());
		}
		SDL_FreeSurface(loaded_surface);
	}

	SDL_QueryTexture(loaded_texture, &format, &access, &width, &height);
	new_texture->w       = width;
	new_texture->h       = height;
	new_texture->texture = loaded_texture;

	return new_texture;
}

/* Function: dw_create_text_tex
 * ----------------------------------------
 * This function receives as an argument the path of the texture
 * to be loaded and returns the pointer to the loaded texture.
 *
 * Arguments:
 *	*texture_text: Text of the texture
 *	color: Color in which the texture will be rendered.
 *
 * Return:
 * 	Pointer to the texture object.
 */
texture_t *dw_create_text_tex(const char *texture_text, SDL_Color text_color)
{
	if (texture_text == NULL || texture_text[0] == '\0' ||
	    g_font == NULL || g_renderer == NULL ||
	    !u8_is_valid(texture_text, strlen(texture_text))) {
		return NULL;
	}

	int          width, height, access;
	unsigned int format;

	texture_t   *new_texture     = (texture_t *)malloc(sizeof(texture_t));
	SDL_Texture *created_texture = NULL;
	if (new_texture == NULL) {
		return NULL;
	}

	// Render text surface
	SDL_Surface *text_surface =
	    TTF_RenderUTF8_Solid(g_font, texture_text, text_color);
	if (text_surface == NULL) {
		printf("Unable to render text surface! SDL_ttf Error: %s\n",
		       TTF_GetError());
		free(new_texture);
		return NULL;
	} else {
		created_texture =
		    SDL_CreateTextureFromSurface(g_renderer, text_surface);
		if (NULL == created_texture) {
			printf("Unable to create texture from rendered text!"
			       "SDL Error: %s\n",
			       SDL_GetError());
			SDL_FreeSurface(text_surface);
			free(new_texture);
			return NULL;
		}

		SDL_FreeSurface(text_surface);
	}

	SDL_QueryTexture(created_texture, &format, &access, &width, &height);
	new_texture->w       = width;
	new_texture->h       = height;
	new_texture->texture = created_texture;

	// Return success
	return new_texture;
}

/* Function: dw_free_texture_array
 * ----------------------------------------------------------------------------
 * Frees a texture array
 *
 * Arguments:
 *	texture: Pointer of the texture array to be freed
 *
 * Return:
 * 	Void
 */
void dw_free_texture_array(texture_array_t *t)
{
	if (t != NULL) {

		for (int i = 0; i < t->size; i++) {
			dw_free_texture(t->t[i]);
			t->t[i] = NULL;
		}
		free(t->t);
		t->t = NULL;
		free(t);
		t = NULL;
	}
}

/* Function: dw_free_texture
 * ----------------------------------------------------------------------------
 * This function receives as an argument the pointer of the texture that
 * is going to be free
 *
 * Arguments:
 *	*texture: Pointer of the texture to be destroyed
 *
 * Return:
 * 	Void
 */
void dw_free_texture(texture_t *texture)
{
	if (texture != NULL) {
		if (texture->texture != NULL) {
			SDL_DestroyTexture(texture->texture);
			texture->texture = NULL;
			texture->w       = 0;
			texture->h       = 0;
		}
		free(texture);
	}
}

/* Function: dw_create_text_tex_array_by_h
 *-----------------------------------------------------------------------------
 * Cretes an array texture for showing wrapped text. The dimension of a given
 * line of the texture is fit by height in a give width dimension.
 *
 * Arguments:
 *	w: width to the column of the text.
 *	h: height of the text
 *  c: color of the drawn text
 *	t: text to be drawn on screen.
 *
 * Return:
 *	Void
 */
texture_array_t *dw_create_text_tex_array_by_h(int w, int h, SDL_Color c,
                                               const char *t)
{
	if (w <= 0 || h <= 0 || t == NULL || t[0] == '\0') {
		return NULL;
	}
	size_t text_length = strlen(t);
	if (text_length > INT_MAX || !u8_is_valid(t, text_length)) {
		return NULL;
	}

	int wrapped_height = ax_get_wrapped_text_height(w, h, t);
	if (wrapped_height <= 0) {
		return NULL;
	}

	texture_array_t *array = calloc(1, sizeof(texture_array_t));
	if (array == NULL) {
		return NULL;
	}
	array->size = wrapped_height / h;
	if (array->size <= 0) {
		free(array);
		return NULL;
	}
	array->t               = calloc(array->size, sizeof(texture_t *));
	if (array->t == NULL) {
		free(array);
		return NULL;
	}


	int   string_size = (int)text_length;
	char *text        = calloc((size_t)string_size + 1, sizeof(char));
	if (text == NULL) {
		free(array->t);
		free(array);
		return NULL;
	}

	int last_fit      = 0;
	int already_drawn = 0;

	int pos = 0;
	for (int i = 0; i <= string_size; i++) {
		if (t[i] == CHAR_SPACE || t[i] == CHAR_NULL || t[i] == CHAR_NEWLINE) {
			if (t[i] == CHAR_NEWLINE && already_drawn > 0 &&
			    i == already_drawn + 1) {
				if (pos < array->size) {
					array->t[pos] = NULL;
					pos++;
				}

				already_drawn = i;
				last_fit      = i;
				continue;
			}

			strncpy(text, t + already_drawn, i - already_drawn);

			if (check_text_fits_width_by_height(text, h, w) == true) {
				last_fit = i;
			}
			if (check_text_fits_width_by_height(text, h, w) == false ||
			    t[i] == CHAR_NEWLINE || t[i] == CHAR_NULL) {
				if (last_fit == already_drawn) {
					puts("The size of the font does not fits width");
					last_fit = string_size;
				}
				memset(text, 0, string_size);

				if (already_drawn == 0) {
					strncpy(text, t + already_drawn, last_fit - already_drawn);
				} else {
					strncpy(text, t + already_drawn + 1,
					        last_fit - already_drawn - 1);
				}

				if (text[0] == '\0') {
					array->t[pos] = NULL;
				} else {
					array->t[pos] = dw_create_text_tex(text, c);
					if (array->t[pos] == NULL) {
						dw_free_texture_array(array);
						free(text);
						return NULL;
					}
				}
				pos++;
				already_drawn = last_fit;
				i             = last_fit;
				memset(text, 0, string_size);
			}
		}
	}
	free(text);
	return array;
}

/* Function: dw_draw_wrapped_texture_by_h
 *-----------------------------------------------------------------------------
 * This function draws text wrapped as images in places in the screen,
 *
 * Arguments:
 *	r: rectangle with the position of the texture
 *	h: height value of the texture
 *  a: array of the texture to be drawn
 *
 * Return:
 *	Void
 */
void dw_draw_wrapped_texture_by_h(SDL_Rect r, int h, texture_array_t *a)
{
	assert(a != NULL && "Text pointer is NULL");

	int y_pos    = r.y + (r.h - a->size * h) / 2;
	int y_offset = h;

	for (int i = 0; i < a->size; i++) {
		texture_t *line_texture = a->t[i];

		if (line_texture != NULL) {
			int width = ax_get_texture_w_fit_h(h, line_texture);

			int x_pos = r.x + (r.w - width) / 2;

			SDL_Rect line_rect = {.x = x_pos, .y = y_pos, .w = width, .h = h};

			dw_draw_texture_fit_h(line_rect, line_texture);
		}

		y_pos += y_offset;
	}
	return;
}



/* Function: dw_draw_rectangle
 *-----------------------------------------------------------------------------
 * Arguments:
 *	x: position x of the upper left corner.
 *	y: position y of the upper left corner.
 *	w: width of the rectangle.
 *  h: height of the rectangle.
 *	c: color of the rectangle.
 *
 * Return:
 *	Void
 */
void dw_draw_rectangle(SDL_Rect r, SDL_Color c)
{
	dw_draw_rect_outline(r, 2, c);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

void dw_draw_rectangle_f(SDL_FRect r, SDL_Color c)
{
	dw_draw_rect_outline_f(r, 2.0f, c);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

bool dw_calculate_rect_outline_edges(SDL_Rect rect, int logical_thickness,
	                                SDL_Rect edges[4])
{
	return calculate_rect_outline_edges(rect, logical_thickness, edges);
}

void dw_draw_rect_outline(SDL_Rect rect, int logical_thickness, SDL_Color color)
{
	SDL_Rect edges[4];
	if (!dw_calculate_rect_outline_edges(rect, logical_thickness, edges)) {
		return;
	}
	for (size_t index = 0; index < 4; index++) {
		fill_rect(edges[index], color);
	}
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

void dw_draw_rect_outline_f(SDL_FRect rect, float logical_thickness,
	                        SDL_Color color)
{
	if (!isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) ||
	    !isfinite(rect.h) || !isfinite(logical_thickness) ||
	    rect.w <= 0.0f || rect.h <= 0.0f || logical_thickness <= 0.0f) {
		return;
	}
	float min_dimension = fminf(rect.w, rect.h);
	float max_thickness = fminf(min_dimension,
	                            floorf(min_dimension / 2.0f + 0.5f));
	if (max_thickness <= 0.0f) {
		max_thickness = min_dimension;
	}
	float thickness = fminf(logical_thickness, max_thickness);
	float left = fminf(thickness, rect.w);
	float right = fminf(thickness, rect.w - left);
	float top = fminf(thickness, rect.h);
	float bottom = fminf(thickness, rect.h - top);
	float inner_height = rect.h - top - bottom;
	SDL_FRect edges[4] = {
		{.x = rect.x, .y = rect.y, .w = rect.w, .h = top},
		{.x = rect.x + rect.w - right, .y = rect.y + top,
		 .w = right, .h = inner_height},
		{.x = rect.x, .y = rect.y + rect.h - bottom,
		 .w = rect.w, .h = bottom},
		{.x = rect.x, .y = rect.y + top, .w = left, .h = inner_height}
	};
	for (size_t index = 0; index < 4; index++) {
		fill_rect_f(edges[index], color);
	}
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

SDL_FRect dw_grow_rect_height(SDL_FRect rect, float height_growth)
{
	assert(rect.h > 0.0f && "Rectangle height must be positive");
	float scale = (rect.h + height_growth) / rect.h;
	float width = rect.w * scale;
	float height = rect.h + height_growth;
	return (SDL_FRect){
		.x = rect.x + (rect.w - width) / 2.0f,
		.y = rect.y + (rect.h - height) / 2.0f,
		.w = width,
		.h = height
	};
}

void dw_pulse_reset(dw_pulse_t *pulse)
{
	assert(pulse != NULL);
	pulse->value = 0.0f;
	pulse->descending = false;
}

float dw_pulse_value(const dw_pulse_t *pulse, float limit)
{
	assert(pulse != NULL);
	if (limit <= 0.0f || pulse->value <= 0.0f) {
		return 0.0f;
	}
	return pulse->value < limit ? pulse->value : limit;
}

float dw_pulse_progress(float value, float limit)
{
	if (limit <= 0.0f || value <= 0.0f) {
		return 0.0f;
	}
	return value < limit ? value / limit : 1.0f;
}

void dw_pulse_advance(dw_pulse_t *pulse, float limit)
{
	assert(pulse != NULL);
	int operand_max = dw_get_animation_limit();
	if (limit <= 0.0f || operand_max <= 0) {
		dw_pulse_reset(pulse);
		return;
	}
	float delta = (float)dw_get_animation_step() * limit / operand_max;

	if (!pulse->descending && pulse->value >= limit) {
		pulse->descending = true;
	} else if (pulse->descending && pulse->value <= 0.0f) {
		pulse->descending = false;
	}

	pulse->value += pulse->descending ? -delta : delta;
	if (pulse->value > limit) {
		pulse->value = limit;
	} else if (pulse->value < 0.0f) {
		pulse->value = 0.0f;
	}
}

/* Function: dw_draw_filled_rectangle
 *-----------------------------------------------------------------------------
 * Draw rectangle with filled content, a color for tthe outline can be
 * specified
 *
 * Arguments:
 *	x: position x of the upper left corner.
 *	y: position y of the upper left corner.
 *	w: width of the rectangle.
 *  h: height of the rectangle.
 *	inside: color of the inside of the rectangle.
 * 	outline: color of the outline of the rectangle.
 *
 * Return:
 *	Void
 */
void dw_draw_filled_rectangle(SDL_Rect r, SDL_Color in, SDL_Color out)
{
	fill_rect(r, in);
	dw_draw_rect_outline(r, 1, out);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

void dw_draw_filled_rectangle_f(SDL_FRect r, SDL_Color in, SDL_Color out)
{
	fill_rect_f(r, in);
	dw_draw_rect_outline_f(r, 1.0f, out);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

void dw_draw_filled_rectangle_with_outline(SDL_Rect rect, SDL_Color fill,
	                                      SDL_Color outline,
	                                      int logical_thickness)
{
	SDL_Rect edges[4];
	if (!dw_calculate_rect_outline_edges(rect, logical_thickness, edges)) {
		return;
	}
	for (size_t index = 0; index < 4; index++) {
		fill_rect(edges[index], outline);
	}
	SDL_Rect inner = inset_rect_from_edges(rect, edges);
	fill_rect(inner, fill);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}

void dw_draw_filled_rectangle_f_with_outline(SDL_FRect rect, SDL_Color fill,
	                                         SDL_Color outline,
	                                         float logical_thickness)
{
	if (!isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) ||
	    !isfinite(rect.h) || !isfinite(logical_thickness) ||
	    rect.w <= 0.0f || rect.h <= 0.0f || logical_thickness <= 0.0f) {
		return;
	}
	float min_dimension = fminf(rect.w, rect.h);
	float max_thickness = fminf(min_dimension,
	                            floorf(min_dimension / 2.0f + 0.5f));
	if (max_thickness <= 0.0f) {
		max_thickness = min_dimension;
	}
	float thickness = fminf(logical_thickness, max_thickness);
	dw_draw_rect_outline_f(rect, thickness, outline);
	float left = fminf(thickness, rect.w);
	float right = fminf(thickness, rect.w - left);
	float top = fminf(thickness, rect.h);
	float bottom = fminf(thickness, rect.h - top);
	fill_rect_f((SDL_FRect){
		.x = rect.x + left,
		.y = rect.y + top,
		.w = rect.w - left - right,
		.h = rect.h - top - bottom
	}, fill);
	SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
}
