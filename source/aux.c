#include "aux.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <assert.h>
#include <stdbool.h>
#include <limits.h>
#include <stdint.h>

#include "dbg.h"
#include "draw_dw.h"
#include "dimensions_dm.h"
#include "mouse_ms.h"
#include "utf8_u8.h"

#define MOVE_DELTA 15
#define FAST_MOVE_DELTA 60
#define ARROW_MDELTA_SLOW 5
#define ARROW_MDELTA_FAST 30
#define CW_MDELTA 15

char *ax_char_space   = " ";
char *ax_char_comma   = ",";
char *ax_char_newline = "\n";
char *ax_char_colon   = ":";
char *ax_char_dash    = "-";
char *ax_level_text   = "Level";

static int move_delta;
static int arrow_mdelta;
#include <sys/stat.h>
#include <string.h>

static int dir_exists(const char *path)
{
	struct stat st;
	return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}

/* Function: ax_get_resource_path
 * -------------------------------------
 * Helper function needed for the app bundle
 *
 * Arguments:
 *	out: path
 *	size: size of the path
 *	relative: relative dir
 *
 * Return:
 *	boolean with the state
 */
void ax_get_resource_path(char *out, size_t out_size, const char *relative)
{
	char *base = SDL_GetBasePath();

	/* Case 1: running inside .app bundle */
	char app_path[512];
	snprintf(app_path, sizeof(app_path), "%s../Resources", base);

	if (dir_exists(app_path)) {
		snprintf(out, out_size, "%s/%s", app_path, relative);
		SDL_free(base);
		return;
	}

	/* Case 2: running from project directory */
	snprintf(out, out_size, "%s%s", base, relative);
	SDL_free(base);
}

bool ax_get_user_data_path(char *out, size_t out_size, const char *relative)
{
	if (out == NULL || out_size == 0) {
		return false;
	}
	out[0] = '\0';
	if (relative == NULL || *relative == '\0') {
		return false;
	}
	char *base = SDL_GetPrefPath("erriveratec", "AssemblyArchitect");
	if (base == NULL) {
		return false;
	}

	size_t base_length = strlen(base);
	const char *separator =
		base_length > 0 && base[base_length - 1] != '/' ? "/" : "";
	int written = snprintf(out, out_size, "%s%s%s", base, separator,
	                       relative);
	SDL_free(base);
	if (written < 0 || (size_t)written >= out_size) {
		out[0] = '\0';
		return false;
	}
	return true;
}

bool ax_chk_mouse_hover_rect(SDL_Rect rect)
{
	int mouse_x = ms_get_mouse_x();
	int mouse_y = ms_get_mouse_y();
	return mouse_x > rect.x && mouse_x < rect.x + rect.w &&
	       mouse_y > rect.y && mouse_y < rect.y + rect.h;
}

void ax_set_arrow_mdelta(bool fast)
{
	if (fast) {
		arrow_mdelta = ARROW_MDELTA_FAST;
	} else {
		arrow_mdelta = ARROW_MDELTA_SLOW;
	}
}

int ax_get_arrow_move_delta(void)
{
	return arrow_mdelta;
}

int ax_get_cw_move_delta(void)
{
	return CW_MDELTA;
}

void ax_set_fast_move_delta(bool state)
{
	move_delta = state ? FAST_MOVE_DELTA : MOVE_DELTA;
}

/* Function: ax_get_move_delta
 *------------------------------------------------------------------------------
 * Gets the move delta variable
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	delta: The movement ammount.
 */
int ax_get_move_delta(void) { return move_delta; }

/* Function: ax_pad_rectangle
 *------------------------------------------------------------------------------
 * This functions takes a rectangle a returns a concentric rectangle offset
 * by the number of pixels specfified in the function.
 *
 * Arguments:
 *	r: The original rectable.
 *	offset: the offset of pixels of the concentric rectanble
 *  inside: the returned rectangle will be inside of the original.
 *			true if inside, false of outside
 *
 * Return:
 *	The new rectangle
 */
SDL_Rect ax_pad_rectangle(SDL_Rect b, int offset, bool inside)
{
	SDL_Rect r;
	if (inside == true) {
		r.x = b.x + offset;
		r.y = b.y + offset;
		r.w = b.w - 2 * offset;
		r.h = b.h - 2 * offset;
	} else {
		r.x = b.x - offset;
		r.y = b.y - offset;
		r.w = b.w + 2 * offset;
		r.h = b.h + 2 * offset;
	}
	return r;
}

/* Function: ax_scale_rect_proportion
 *------------------------------------------------------------------------------
 * This function scales a rectangle and keeps the center. It scales it according
 * to the width and height of the rectangle.
 * Value of 1 is no change. 1.2 is 20% percent
 *
 * Arguments:
 *	r: The original rectable.
 *	scale: The value to which the rectangle will be scaled.
 *
 * Return:
 *	The new rectangle
 */
SDL_Rect ax_scale_rect_proportion(SDL_Rect r, float scale)
{
	SDL_Rect b;
	b.w = (int)r.w * scale;
	b.h = (int)r.h * scale;

	int x_center = r.x + r.w / 2;
	int y_center = r.y + r.h / 2;

	b.x = x_center - b.w / 2;
	b.y = y_center - b.h / 2;

	return b;
}

/* Function: ax_scale_rect_percentage
 *------------------------------------------------------------------------------
 * This function scales a rectangle and keeps the center. It scales it according
 * to the width and height of the rectangle.
 * Value of 1 is 100% increment, .20 is 20 percent/
 *
 * Arguments:
 *	r: The original rectable.
 *	scale: The value to which the rectangle will be scaled.
 *
 * Return:
 *	The new rectangle
 */
SDL_Rect ax_scale_rect_percentage(SDL_Rect r, float scale)
{
	SDL_Rect scaled;
	if (!ax_calculate_scaled_rect_percentage(r, scale, &scaled)) {
		SDL_Log("Invalid rectangle percentage expansion");
		return (SDL_Rect){0};
	}
	return scaled;
}

bool ax_calculate_scaled_rect_percentage(SDL_Rect rect, float scale,
	                                     SDL_Rect *scaled)
{
	if (scaled == NULL || rect.w <= 0 || rect.h <= 0 ||
	    !isfinite(scale) || scale < 0.0f) {
		return false;
	}
	const float offsets[] = {
		scale * (float)rect.w, scale * (float)rect.h,
		2 * scale * (float)rect.w, 2 * scale * (float)rect.h
	};
	for (size_t index = 0; index < sizeof(offsets) / sizeof(offsets[0]);
	     index++) {
		if (!isfinite(offsets[index]) || (double)offsets[index] > INT_MAX) {
			return false;
		}
	}
	int64_t x = (int64_t)rect.x - (int)offsets[0];
	int64_t y = (int64_t)rect.y - (int)offsets[1];
	int64_t width = (int64_t)rect.w + (int)offsets[2];
	int64_t height = (int64_t)rect.h + (int)offsets[3];
	if (x < INT_MIN || y < INT_MIN || width > INT_MAX ||
	    height > INT_MAX || x + width > INT_MAX || y + height > INT_MAX) {
		return false;
	}
	*scaled = (SDL_Rect){.x = (int)x, .y = (int)y,
	                     .w = (int)width, .h = (int)height};
	return true;
}

/* Function: ax_get_w_fit_h
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 */
int ax_get_texture_h_fit_w(int w, texture_t *t)
{
	float h = (float)(t->h * w) / t->w;
	return (int)h;
}

/* Function: ax_get_w_fit_h
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	Void.
 */
int ax_get_texture_w_fit_h(int h, texture_t *t)
{
	float w = (float)(t->w * h) / t->h;
	return (int)w;
}

/* Function: ax_create_string_append_hex
 *------------------------------------------------------------------------------
 * Creates a string with a number attached to the end, there is not prepend
 * zero value added.
 *
 * Arguments:
 * s: string to be used in the first part
 * n: number that will be used.
 *
 * Return:
 *	char * to the created string.
 *
 */
char *ax_create_string_append_hex(char *s, int n)
{
	assert(s != NULL && "The string pointer is NULL");

	char *string = NULL;
	char *number = NULL;

	number = ax_number_to_hex_string_two_digits(n);
	check_mem(number);
	string = malloc(sizeof(char) * (strlen(s) + strlen(ax_char_space) +
	                                      strlen(number) + 1));
	check_mem(string);

	strcpy(string, s);
	strcat(string, ax_char_space);
	strcat(string, number);

error:
	free(number);
	return string;
}

/* Function: ax_get_text_h_fit_w
 * -----------------------------------------------------------------------------
 * This function receives a text string and a width value for that string and
 * returns the height that the text will need
 *
 * Arguments:
 *	w: width dimension.
 *	text: the text that will be checked
 *
 * Return:
 *	height of the text.
 */
int ax_get_text_h_fit_w(int w, char *text)
{
	if (w <= 0 || text == NULL) {
		return 0;
	}

	texture_t *text_texture = NULL;

	text_texture = dw_create_text_tex(text, C_WHITE);
	if (text_texture == NULL || text_texture->h <= 0) {
		dw_free_texture(text_texture);
		return 0;
	}

	float scale       = get_scale_fit_width(w, text_texture);
	int   text_height = (int)text_texture->h * scale;

	dw_free_texture(text_texture);

	return text_height;
}

/* Function: get_text_width_fits_height
 * -----------------------------------------------------------------------------
 * This function receives a text string and a height value for that string and
 * returns the
 *
 * Arguments:
 *	h: height dimension.
 *	text: the text that will be checked
 *
 * Return:
 *	width of the text.
 */
int get_text_width_fits_height(int h, char *text)
{
	if (h <= 0 || text == NULL) {
		return 0;
	}

	texture_t *text_texture = NULL;

	text_texture = dw_create_text_tex(text, C_WHITE);
	if (text_texture == NULL || text_texture->h <= 0) {
		dw_free_texture(text_texture);
		return 0;
	}

	float scale      = get_scale_fit_height(h, text_texture);
	int   text_width = (int)text_texture->w * scale;

	dw_free_texture(text_texture);

	return text_width;
}

/* Function: get_scale_fit_height
 * -----------------------------------------------------------------------------
 * This function receives a texture and a height value and returns the
 * corresponding scale factor of the texture to fit the received height value.
 *
 * Arguments:
 *	h: height dimension.
 *	t: texture that will be used for calculating the dimension.
 *
 * Return:
 *	The calculated scale that fits the height for the texture
 */
float get_scale_fit_height(int h, texture_t *texture)
{
	assert(NULL != texture && "The texture pointer is NULL");

	float scale_h = (float)h / texture->h;
	return scale_h;
}

/* Function: get_scale_fit_width
 * -----------------------------------------------------------------------------
 * This function receives a texture and a width value and sets the
 * corresponding scale factor of the texture to fit the received width value.
 *
 * Arguments:
 *	w: width dimension.
 *	t: texture that will be used for calculating the dimension.
 *
 * Return:
 *	The calculated scale that fits the height for the texture
 */
float get_scale_fit_width(int w, texture_t *texture)
{
	assert(NULL != texture && "The texture pointer is NULL");

	float scale_w = (float)w / texture->w;
	return scale_w;
}

/* Function: ax_get_x_delta_div
 * ----------------------------------------------------------------------------
 * Delta will be calculated according to the proportions of the x and y
 * of the final values
 *
 * Arguments:
 *	x1: origin
 *	x2: destiny
 * 	y1: origin
 *	y2: destiny
 *
 * Return:
 * 	The delta movement according to distance.
 */
int ax_get_x_delta_div(int x1, int x2, int y1, int y2)
{
	int   x_dis = abs(x1 - x2);
	int   y_dis = abs(y1 - y2);
	float prop;

	if (x_dis > y_dis) {
		prop = 1;
	} else {
		prop = (float)y_dis / (float)x_dis;
	}
	return prop;
}

/* Function: ax_get_y_delta_div
 * ----------------------------------------------------------------------------
 * Delta will be calculated according to the proportions of the x and y
 * of the final values
 *
 * Arguments:
 *	x1: origin
 *	x2: destiny
 * 	y1: origin
 *	y2: destiny
 *
 * Return:
 * 	The delta movement according to distance.
 */
int ax_get_y_delta_div(int x1, int x2, int y1, int y2)
{
	int   x_dis = abs(x1 - x2);
	int   y_dis = abs(y1 - y2);
	float prop;

	if (y_dis > x_dis) {
		prop = 1;
	} else {
		prop = (float)x_dis / (float)y_dis;
	}
	return prop;
}
/* Function: ax_get_movement_delta
 * ----------------------------------------------------------------------------
 * This function receives two values and returns a movement delta, according
 * to the distance of the two values, higher the distance, higher de movement
 * delta.
 *
 * Arguments:
 *	v1: first value to be considered.
 * 	v2: second value
 *	max_delta: maximum delta value that the function will use.
 *
 * Return:
 * 	The delta movement according to distance.
 */
int ax_get_movement_delta(int v1, int v2, int max_delta)
{
	int distance = abs(v1 - v2);

	float half_delta = (float)max_delta / 2;

	int delta = 0;

	if (distance < 4) {
		delta = 1;
	} else if (distance <= half_delta / 2) {
		delta = half_delta / 4;
	} else if (distance <= half_delta) {
		delta = half_delta / 2;
	} else if (distance <= max_delta) {
		delta = half_delta;
	} else {
		delta = max_delta;
	}
	return delta;
}

/* Function: ax_number_to_hex_string_two_digits
 * ----------------------------------------------------------------------------
 * Receives a number as a parameter and returns a string of the hex value
 * of the number
 *
 * Arguments:
 *	int number
 *
 * Return:
 *	string with the converted number with two digits of the hex value
 */
char *ax_number_to_hex_string_two_digits(int number)
{
	assert(number >= 0 && number < 100 && "Invalid number value");
	char *number_hex = malloc(sizeof(char) * 3);
	snprintf(number_hex, 3, "%02X", number & 0xFF);
	return number_hex;
}

/* Function: ax_number_to_string_two_digits
 * ----------------------------------------------------------------------------
 * Receives a number as a parameter and returns a string of two digits of the
 * number
 *
 * Arguments:
 *	int number
 *
 * Return:
 *	string with the converted number with two digits nomenclature
 */
char *ax_number_to_string_two_digits(int number)
{
	assert(number >= 0 && number < 100 && "Invalid number value");
	char *number_text = NULL;
	if (number < 10) {
		number_text = ax_number_to_string_prepend_zero(number);
	} else {
		number_text = ax_number_to_string(number);
	}
	return number_text;
}
/* Function: ax_number_to_string_prepend_zero
 * ----------------------------------------------------------------------------
 * This function receives receives an integer and it returns it as a
 * string form with a prepend zero as the first character
 *
 * Arguments:
 *	int number
 *
 * Return:
 *	string with the converted number with a leading zero
 */
char *ax_number_to_string_prepend_zero(int number)
{
	char *text = malloc(sizeof(char) * 3);
	snprintf(text, 3, "%02d", number);
	return text;
}

/* Function: number_to_string
 * -------------------------------------
 * This function receives receives an integer and it returns it as a
 * string form that can be used to generate a texture and display it
 * on screen.
 *
 * Arguments:
 *	int number
 *
 * Return:
 *	char *string_number
 */

char *ax_number_to_string(int number)
{
	int length = number == NO_VALUE ? 1 : snprintf(NULL, 0, "%d", number);
	if (length < 0) {
		return NULL;
	}
	size_t size = (size_t)length + 1;
	char *text = malloc(size);
	if (text == NULL) {
		return NULL;
	}
	if (number == NO_VALUE) {
		memcpy(text, "-", size);
	} else {
		snprintf(text, size, "%d", number);
	}
	return text;
}

/* Function: check_text_fits_width_by_height
 * -------------------------------------
 * This function receives receives a string and verifies if it fits in a
 * given width using a given height
 *
 * Arguments:
 *	t: text that the comparison will be done
 *	h: height to be used
 *	w: width that is going to be verified if it fits
 *
 * Return:
 *	true if it fits.
 * 	false if it not fits
 */
bool check_text_fits_width_by_height(char *t, int h, int w)
{
	if (t == NULL || h <= 0 || w <= 0) {
		return false;
	}
	if (t[0] == '\0') {
		return true;
	}

	bool       check        = false;
	texture_t *text_texture = NULL;

	text_texture = dw_create_text_tex(t, C_WHITE);
	if (text_texture == NULL || text_texture->h <= 0) {
		dw_free_texture(text_texture);
		return false;
	}

	float scale_by_height   = (float)h / (float)text_texture->h;
	float scaled_text_width = (float)text_texture->w * scale_by_height;
	if (scaled_text_width < w) {
		check = true;
	}

	dw_free_texture(text_texture);
	return check;
}

/* Function: get_text_width
 * -------------------------------------
 * This functions receives a string parameter and returns the width in pixels
 * of that string using an specified scale factor
 *
 * Arguments:
 *	text: the text that is the width will be calculated
 *	scale: the scale factor of that specific text
 *
 * Return:
 *	An integer with the width of string
 */

int get_text_width(char *text, float scale)
{
	texture_t *text_texture = NULL;

	text_texture = dw_create_text_tex(text, C_WHITE);
	if (text_texture == NULL || text_texture->h <= 0) {
		dw_free_texture(text_texture);
		return 0;
	}

	int scaled_text_width = (float)text_texture->w * scale;

	dw_free_texture(text_texture);

	return scaled_text_width;
}

/* Function: ax_get_wrapped_text_height
 * -----------------------------------------------------------------------------
 * This function calculates the height required for a warped text in a given
 * scale with a give width.
 *
 * Arguments:
 *	w: width to the column of the text.
 *	h: height of the text.
 *	t: text to be measured.
 *
 * Return:
 *	Returns the height value of the box
 */
int ax_get_wrapped_text_height(int w, int h, const char *t)
{
	if (w <= 0 || h <= 0 || t == NULL) {
		return 0;
	}
	size_t string_length = strlen(t);
	if (string_length > INT_MAX || !u8_is_valid(t, string_length)) {
		return 0;
	}

	int y_pos       = 0;
	int y_offset    = h;
	int string_size = (int)string_length;

	char *text = calloc((size_t)string_size + 1, sizeof(char));
	check_mem(text);
	int last_fit      = 0;
	int already_drawn = 0;
	for (int i = 0; i <= string_size; i++) {
		if (t[i] == CHAR_SPACE || t[i] == CHAR_NULL || t[i] == CHAR_NEWLINE) {
			if (t[i] == CHAR_NEWLINE && already_drawn > 0 &&
			    i == already_drawn + 1) {
				y_pos += y_offset;
				already_drawn = i;
				last_fit      = i;
				continue;
			}

			strncpy(text, t + already_drawn, i - already_drawn);

			if (check_text_fits_width_by_height(text, h, w) == true) {
				last_fit = i;
			}
			if (check_text_fits_width_by_height(text, h, w) == false ||
			    CHAR_NULL == t[i] || t[i] == CHAR_NEWLINE) {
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
				y_pos += y_offset;
				already_drawn = last_fit;
				i             = last_fit;
				memset(text, 0, string_size);
			}
		}
	}
	free(text);
error:
	return y_pos;
}
