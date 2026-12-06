#ifndef DRAW_DW_H
#define DRAW_DW_H
#include <SDL.h>
#include <stdbool.h>

#define WRAPPED_TEXT_X_OFFSET 5
#define DW_TEXT_HIGHLIGHT_GROWTH_FACTOR 4.0f //3.98 to match chaging operand

typedef struct texture_t{
	int w;
	int h;
	SDL_Texture *texture;
} texture_t;

typedef struct texture_array_t{
	int size;
	texture_t **t;
} texture_array_t;

/* Ping-pong animation state whose value is measured in pixels. */
typedef struct dw_pulse_t {
	float value;
	bool descending;
} dw_pulse_t;

texture_t *dw_load_texture(const char *path);
/* Accepts nonempty valid UTF-8; the returned texture is owned by the caller. */
texture_t *dw_create_text_tex(const char *texture_text, SDL_Color text_color);
texture_array_t *dw_create_text_tex_array_by_h(
	int w, int h, SDL_Color c, const char *t);

void dw_free_texture(texture_t *texture);
void dw_free_texture_array(texture_array_t *t);

void dw_draw_rectangle(SDL_Rect r, SDL_Color c);
void dw_draw_rectangle_f(SDL_FRect r, SDL_Color c);
/* Calculates non-overlapping top, right, bottom, and left edges.
 * Thickness is clamped to ceil(half the smaller rectangle extent). */
bool dw_calculate_rect_outline_edges(SDL_Rect rect, int logical_thickness,
	                                SDL_Rect edges[4]);
void dw_draw_rect_outline(SDL_Rect rect, int logical_thickness, SDL_Color color);
void dw_draw_rect_outline_f(SDL_FRect rect, float logical_thickness,
	                        SDL_Color color);
/* These legacy filled helpers retain a one-logical-pixel outline. */
void dw_draw_filled_rectangle(SDL_Rect r, SDL_Color in, SDL_Color out);
void dw_draw_filled_rectangle_f(SDL_FRect r, SDL_Color in, SDL_Color out);
void dw_draw_filled_rectangle_with_outline(SDL_Rect rect, SDL_Color fill,
	                                      SDL_Color outline,
	                                      int logical_thickness);
void dw_draw_filled_rectangle_f_with_outline(SDL_FRect rect, SDL_Color fill,
	                                         SDL_Color outline,
	                                         float logical_thickness);
SDL_FRect dw_grow_rect_height(SDL_FRect rect, float height_growth);
/* Reset, sample, and advance a pixel-valued pulse using operand cycle timing. */
void dw_pulse_reset(dw_pulse_t *pulse);
float dw_pulse_value(const dw_pulse_t *pulse, float limit);
float dw_pulse_progress(float value, float limit);
void dw_pulse_advance(dw_pulse_t *pulse, float limit);
int dw_get_animation_limit(void);
int dw_get_animation_step(void);
void dw_draw_thick_rect(SDL_Rect r, int w, SDL_Color c);

int dw_draw_texture_fit_h(SDL_Rect r, texture_t *t);
int dw_draw_texture_fit_h_f(SDL_FRect r, texture_t *t);
int dw_draw_texture_rect_f(SDL_FRect r, texture_t *t);
int dw_draw_texture_center_fit_h(SDL_Rect r, texture_t *t);
int dw_draw_texture_fits_width(SDL_Rect r, texture_t *t);
void dw_draw_wrapped_texture_by_h(SDL_Rect r, int h, texture_array_t *a);
void dw_draw_rotated_texture_fits_h(int x, int y, int h, double angle, 
															      texture_t *t);
void dw_draw_iface_box(SDL_Rect r, texture_t *header);
void dw_draw_iface_box_with_status(SDL_Rect r, texture_t *header,
								   bool success);
SDL_Rect dw_get_iface_content_box(SDL_Rect b);
/* Calculates frame height for a positive content height; leaves output
 * unchanged on failure. */
bool dw_get_iface_outer_height_for_content(int content_height,
	                                      int *outer_height);
/* Centers a positive-size interface box on the logical canvas. Odd leftover
 * pixels remain on the right or bottom; invalid or oversized boxes fail. */
bool dw_get_iface_centered_box(int width, int height, SDL_Rect *box);
/* Header area used by dw_draw_iface_box for centered title placement. */
SDL_Rect dw_get_iface_header_box(SDL_Rect b);
/* Calculates the centered header-text bounds, reducing its height only when
 * needed to fit the existing header area. */
bool dw_get_iface_header_text_rect(
	SDL_Rect b, texture_t *header, SDL_Rect *text_rect);

void dw_draw_inner_shadow_lines(SDL_Rect r, 
								SDL_Color top_left, 
								SDL_Color bottom_right);
//revie usage
int dw_get_ofs_iface_filled_border(void);

void dw_set_texture_color_mod(texture_t *t, SDL_Color c);
void dw_set_array_texture_color_mod(texture_array_t *t, SDL_Color c);

int dw_get_h_iface_header_txt(void);
SDL_Rect dw_get_iface_big_center_box(void);
SDL_Rect dw_get_iface_big_lower_box(void);



extern SDL_Color C_WHITE;
extern SDL_Color C_BLACK;
extern SDL_Color C_NEARBLACK;
extern SDL_Color C_SOFTBLACK;
extern SDL_Color C_RED;
extern SDL_Color C_ORANGE;
extern SDL_Color C_CYAN;
extern SDL_Color C_YELLOW;
extern SDL_Color C_MAGENTA;
extern SDL_Color C_GREEN;
extern SDL_Color C_TERMINAL_GREEN;
extern SDL_Color C_GREY;
extern SDL_Color C_SHADOWGREY;
extern SDL_Color C_CHARCOALGREY;
extern SDL_Color C_SILVERGREY;
extern SDL_Color C_LIGHTGREY;
extern SDL_Color C_VERYLIGHTGREY;
extern SDL_Color C_DARKGREY;
extern SDL_Color C_DIMGREY;
extern SDL_Color C_BLUE;
extern SDL_Color C_AMBER;
extern SDL_Color C_SUCCESS_GREEN;
extern SDL_Color C_FAILURE_RED;
#endif

