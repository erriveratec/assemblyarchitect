#ifndef CODE_LAYOUT_CLY_H
#define CODE_LAYOUT_CLY_H

#include <stdbool.h>
#include <SDL.h>

bool cly_calculate_challenge_frame_rect(
	SDL_Rect text_bounds, SDL_Rect container, int allowance, SDL_Rect *frame);
bool cly_calculate_pending_operand_rect(
	SDL_Rect base_operand_rect, float normalized_progress, int animation_limit,
	SDL_Rect *animated_operand_rect);
SDL_Rect cly_calculate_stage_code_box(
	SDL_Rect instruction_bounds, SDL_Rect stage_buttons,
	Uint32 width, Uint32 y);
int cly_code_line_spacing(int button_height, int vertical_padding);
int cly_operand_offset(int button_width, int horizontal_padding, int operand);
int cly_code_line_y(int base_y, int spacing, int position, int list_size);
SDL_Rect cly_code_line_rect(SDL_Rect base, int x_offset, int spacing,
	int position, int list_size);
bool cly_rect_contains_point(SDL_Rect rect, int x, int y);
/* Uses half-open rectangle bounds; false for empty rectangles. */
bool cly_rect_contains_rect(SDL_Rect outer, SDL_Rect inner);
int cly_code_line_position_at_y(
	int first_y, int spacing, int list_size, int y);
/* Calculates scroll-delta bounds in logical-canvas coordinates.
 * viewport: visible viewport rectangle; only y/h are used.
 * target_y/target_h: target span's current logical-canvas y and height.
 * margin: requested context space above/below the target; negatives act as 0.
 * min_delta/max_delta: inclusive content-scroll delta limits.
 * out_lo/out_hi: caller-owned outputs for the inclusive valid delta interval.
 * Positive deltas move content down; negative deltas move it up. If the
 * requested margin leaves no room, it is reduced to fit; a target taller than
 * the viewport aligns its top with the viewport top. The interval is
 * intersected with the content limits, or collapsed to the nearest limit
 * when they do not intersect. Returns false for invalid dimensions/ranges or
 * NULL outputs, without changing outputs.
 */
bool cly_calculate_reveal_scroll_range(
	SDL_Rect viewport, int target_y, int target_h, int margin,
	int min_delta, int max_delta, int *out_lo, int *out_hi);

#endif
