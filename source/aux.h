#ifndef AUX_AX_H
#define AUX_AX_H

#include <stdbool.h>
#include "draw_dw.h"

// For values not assigned
#define NO_VALUE (-2147483647)

// For the return of functions
#define SUCCESS 0
#define FAIL 1

//For string comparisons
#define STRING_EQUAL 0

// ASCII characters
#define CHAR_SPACE 32
#define CHAR_NULL 0
#define CHAR_NEWLINE 10

// Text for the data reading of the levels
#define CHAR_SIZE 1

#define AX_STR_BACK "BACK"
#define AX_STR_CONT "CONTINUE"


//#define MOVEMENT_DELTA 15

extern char *ax_char_space;
extern char *ax_char_comma;
extern char *ax_char_newline;
extern char *ax_char_colon;
extern char *ax_level_text;
extern char *ax_char_dash;

//Boxes memeber definition used in several functions
enum box_member {
	MEMBER_MIN, 
	MEMBER_X, 
	MEMBER_Y, 
	MEMBER_W, 
	MEMBER_H, 
	MEMBER_MAX};

void ax_get_resource_path(char *out, size_t out_size, const char *relative);
/* Writes a writable SDL user-data path into caller-owned storage. Returns
 * false for invalid input, path resolution failure, or output truncation. */
bool ax_get_user_data_path(char *out, size_t out_size, const char *relative);
char *ax_number_to_string(int number);
/* Returns false for invalid input, render failure, or text that does not fit. */
bool check_text_fits_width_by_height(char *t, int h, int w);
char *ax_number_to_string_prepend_zero(int number);
char *ax_number_to_hex_string_two_digits(int number);
int ax_get_movement_delta(int v1, int v2, int max_delta);
/* Pixel height; returns 0 for invalid UTF-8 or failed measurement. */
int ax_get_wrapped_text_height(int w, int h, const char *t);
float get_scale_fit_height(int h, texture_t *texture);
float get_scale_fit_width(int w, texture_t *texture);
/* Pixel width; returns 0 for invalid input or failed measurement. */
int get_text_width_fits_height(int h, char *text);
/* Pixel height; returns 0 for invalid input or failed measurement. */
int ax_get_text_h_fit_w(int w, char *text);
char *ax_create_string_append_hex(char *s,  int n);
char *ax_number_to_string_two_digits(int number);
int ax_get_texture_w_fit_h(int h, texture_t *t);
int ax_get_texture_h_fit_w(int w, texture_t *t);
SDL_Rect ax_pad_rectangle(SDL_Rect b, int offset, bool inside);
SDL_Rect ax_scale_rect_proportion(SDL_Rect b, float scale);
SDL_Rect ax_scale_rect_percentage(SDL_Rect b, float scale);
/* Checked nonnegative percentage expansion, preserving the legacy float
 * arithmetic and truncation. Output is unchanged on invalid input/overflow. */
bool ax_calculate_scaled_rect_percentage(SDL_Rect rect, float scale,
	                                     SDL_Rect *scaled);

void ax_set_fast_move_delta(bool state);
int ax_get_move_delta(void);
int ax_get_arrow_move_delta(void);
int ax_get_cw_move_delta(void);
void ax_set_arrow_mdelta(bool fast);

int ax_get_x_delta_div(int x1, int x2, int y1, int y2);
int ax_get_y_delta_div(int x1, int x2, int y1, int y2);

bool ax_chk_mouse_hover_rect(SDL_Rect r);
#endif


