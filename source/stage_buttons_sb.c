#include "stage_buttons_sb.h"

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <limits.h>
#include "instruction_layout_il.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "ui/reset_menu_rm.h"
#include "dimensions_dm.h"
#include "assert.h"
#include "media/audio_au.h"
#include "aux.h"
#include <math.h>
#include "gameplay/highlight_animation_ha.h"
#include "gameplay/level_presentation_lp.h"
#include "localization_l10n.h"
#include "ui/typography_ty.h"
#include "ui/ui_metrics_um.h"

static Uint32 STAGE_BUTTONS_MOVEMENT_DELTA = 10;
static Uint32 RET_BUTTON_W = 90;
static Uint32 RET_BUTTON_H = 75;
static Uint32 RST_BTN_W = 90;
static Uint32 RST_BTN_H = 75;

static Uint32 STAGE_BUTTON_W = 60;
static Uint32 STAGE_BUTTON_H = 60;

static Uint32 SCREEN_BORDERS_OFS = 5;
static int get_hidden_stage_buttons_y(void)
{
	return dm_get_logical_height() + 150;
}

static bool g_step_btns_avail = true;
static bool g_stage_buttons_visible = false;
static unsigned int g_step_highlight_sources;
static unsigned int g_fast_highlight_sources;
static bool g_stage_button_highlight;
static float g_stage_button_highlight_value;

texture_t *stop_button = NULL;
texture_t *fast_button = NULL;
texture_t *play_button = NULL;
texture_t *step_forward_button = NULL;
texture_t *return_button = NULL;
texture_t *reset_button = NULL;
texture_t *tutorial_review_button = NULL;

iface_btn_t *stop;
iface_btn_t *fast;
iface_btn_t *play;
iface_btn_t *step;
iface_btn_t *ret_btn;
iface_btn_t *rst_btn;
static iface_btn_t *tutorial_review_btn;
typedef struct sb_cached_label_t {
	l10n_key_t key;
	texture_t *texture;
	uint64_t revision;
	uint64_t failed_revision;
} sb_cached_label_t;
static sb_cached_label_t reset_label = {
	.key = L10N_KEY_STAGE_BUTTON_RESET
};
static sb_cached_label_t tutorial_review_label = {
	.key = L10N_KEY_TUTORIAL_REVIEW_SHOW
};
static bool tutorial_review_visible;
static bool tutorial_review_blocked;
static bool g_modal_input_blocked;

static SDL_Rect get_return_button_box(void);
static SDL_Rect get_rst_btn_box(void);
static SDL_Rect get_tutorial_review_btn_box(void);
static int get_ofs_space_stage_buttons(void);
static void sb_draw_cached_label(const SDL_Rect *button_rect,
	                             sb_cached_label_t *label_cache);
static void sb_destroy_cached_label(sb_cached_label_t *label_cache);

static SDL_Rect get_highlighted_button_rect(SDL_Rect rect)
{
	int growth = (int)(g_stage_button_highlight_value *
	                   DW_TEXT_HIGHLIGHT_GROWTH_FACTOR);
	SDL_Rect highlighted = {
		.w = (int)(rect.w * (float)(rect.h + growth) / rect.h),
		.h = rect.h + growth
	};
	highlighted.x = rect.x - (highlighted.w - rect.w) / 2;
	highlighted.y = rect.y - (highlighted.h - rect.h) / 2;
	return highlighted;
}

static void draw_stage_button(iface_btn_t *button,
							  int button_id,
							  bool blocked,
							  Mix_Chunk *hover_sound)
{
	if ((button_id == STEP &&
	     (g_step_highlight_sources != 0)) ||
	    (button_id == FAST && g_fast_highlight_sources != 0)) {
		bt_draw_iface_btn_at_rect(button,
		                          get_highlighted_button_rect(button->r),
		                          blocked, hover_sound);
		return;
	}
	bt_draw_iface_btn(button, blocked, hover_sound);
}

/* Function: sb_get_escape_state
 * ----------------------------------------------------------------------------
 * This function return the boolean state of the state.
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	Boolean with the state fo the escape_menu variable
 */
bool sb_chk_rst_esc_menu_active(void)
{
	bool active = (rm_chk_rst_menu_state() || em_get_escape_state());
	return active;
}

void sb_set_modal_input_blocked(bool blocked)
{
	g_modal_input_blocked = blocked;
}

/* Drawing-only state: background buttons stay visible but show no hover. */
static bool sb_chk_draw_blocked(void)
{
	return g_modal_input_blocked || sb_chk_rst_esc_menu_active();
}

/* Function: get_ofs_space_stage_buttons
 * -----------------------------------------------------------------------------
 *	Return the offset value of the contents of the buffer. 
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	int with the offset
 */
static int get_ofs_space_stage_buttons(void)
{
	SDL_Rect sb = sb_get_stage_btns();
	return sb.w/2;
}

/* Function: sb_get_stage_btns
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the object, x and y are initialize at 0
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
SDL_Rect sb_get_stage_btns(void)
{
	SDL_Rect b;
	SDL_Rect ib = il_get_initial_instruction_bounds();
	int sh = dm_get_logical_height();
	int shadow = bt_get_ofs_button_shadow();
	b.w = STAGE_BUTTON_W;
	b.h = STAGE_BUTTON_H;
	b.x = ib.x + ib.w;
	b.y = sh - b.h - 2*shadow;
	return b;
}

/* Function: get_rst_btn_box
 * -----------------------------------------------------------------------------
 * Returns the box of the reset button of the stage
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
static SDL_Rect get_rst_btn_box(void)
{
	SDL_Rect ret_box = get_return_button_box();
	SDL_Rect b;
	b.w = RST_BTN_W;
	b.h = RST_BTN_H;
	b.x = ret_box.x;
	b.y = ret_box.y - b.h - 3*bt_get_ofs_button_shadow();	
	return b;
}

static SDL_Rect get_tutorial_review_btn_box(void)
{
	SDL_Rect reset = get_rst_btn_box();
	SDL_Rect ret = get_return_button_box();
	int gap = ret.y - (reset.y + reset.h);
	return (SDL_Rect){
		.x = reset.x,
		.y = reset.y - reset.h - gap,
		.w = reset.w,
		.h = reset.h
	};
}



/* Function: get_return_button_box
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the object, x and y are initialize at 0
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
static SDL_Rect get_return_button_box(void)
{
	int logical_height = dm_get_logical_height();
	SDL_Rect b;
	b.w = RET_BUTTON_W;
	b.h = RET_BUTTON_H;
	b.x = SCREEN_BORDERS_OFS;
	b.y = logical_height - b.h - 2*bt_get_ofs_button_shadow();
	return b;
}

/* Function: sb_set_step_btns_avail
 * ----------------------------------------------------------------------------
 * Sets the global variable that determines if the step buttons will be shown
 * as a part of a level.
 *
 * Arguments:
 * 	state: state that the g_step_btns_avail variable will be set
 *
 * Return:
 *	Void.	
 */
void sb_set_step_btns_avail(bool state)
{
	g_step_btns_avail = state;
}

bool sb_are_step_btns_avail(void)
{
	return g_step_btns_avail;
}

/* Function: sb_get_sb_rect
 * -----------------------------------------------------------------------------
 * Return the rectangle element of a stage button member
 *
 * Arguments:
 * member: The specific member that is being requested.
 *
 * Return:
 *	The rect of the requested member.
 */
SDL_Rect sb_get_sb_rect(int member)
{
	SDL_Rect r;
	switch (member){
		case STOP:
			r = stop->r;
			break;
		case STEP:
			r = step->r;
			break;
		case PLAY:
			r = play->r;
			break;
		case FAST:
			r = fast->r;
			break;
	}
	return r;
}


/* Function: sb_get_play_button_member
 * -----------------------------------------------------------------------------
 * This function returns the solicited button value from the play button
 *
 * Arguments:
 * member: The specific member that is being requested.
 *
 * Return:
 *	The accessed member.
 */
int sb_get_play_button_member(int member)
{
	assert(member > MEMBER_MIN && member < MEMBER_MAX && "Invalid member");

	int return_value;
	switch (member){
		case MEMBER_X:
			return_value = play->r.x;
			break;
		case MEMBER_Y:
			return_value = play->r.y;
			break;
		case MEMBER_W:
			return_value = play->r.w;
			break;
		case MEMBER_H:
			return_value = play->r.h;
			break;
	}
	return return_value;
}


/* Function: adjust_stage_buttons_position
 * -------------------------------------
 * Arguments:
 * 	status:
 *
 * Return:
 *	Void.
 */
void adjust_stage_buttons_position(int code_size)
{
	int hidden_y = get_hidden_stage_buttons_y();
	SDL_Rect sb = sb_get_stage_btns();
	int y_final;
	if (lp_are_controls_visible_when_empty()) {
		g_stage_buttons_visible = true;
		stop->r.y = sb.y;
		fast->r.y = sb.y;
		play->r.y = sb.y;
		step->r.y = sb.y;
		return;
	} else if (code_size <= 0){
		g_stage_buttons_visible = false;
		y_final = hidden_y;
	} else {
		g_stage_buttons_visible = true;
		y_final = sb.y;
	}

	int delta = STAGE_BUTTONS_MOVEMENT_DELTA;

	if (stop->r.y < y_final){
		stop->r.y += delta;
		fast->r.y += delta;
		play->r.y += delta;
		step->r.y += delta;
	} else if (stop->r.y > y_final){
		stop->r.y -= delta;
		fast->r.y -= delta;
		play->r.y -= delta;
		step->r.y -= delta;
	}

}

void sb_handle_screen_resize(void)
{
	if (ret_btn != NULL){
		ret_btn->r = get_return_button_box();
	}
	if (rst_btn != NULL){
		rst_btn->r = get_rst_btn_box();
	}
	if (tutorial_review_btn != NULL) {
		tutorial_review_btn->r = get_tutorial_review_btn_box();
	}

	if (stop == NULL || fast == NULL || play == NULL || step == NULL){
		return;
	}

	SDL_Rect sb = sb_get_stage_btns();
	int space = get_ofs_space_stage_buttons();
	int y = g_stage_buttons_visible ? sb.y :
					get_hidden_stage_buttons_y();

	stop->r = (SDL_Rect){.x = sb.x, .y = y, .w = sb.w, .h = sb.h};
	step->r = (SDL_Rect){.x = sb.x + sb.w + space,
						 .y = y, .w = sb.w, .h = sb.h};
	play->r = (SDL_Rect){.x = sb.x + 2 * (sb.w + space),
						 .y = y, .w = sb.w, .h = sb.h};
	fast->r = (SDL_Rect){.x = sb.x + 3 * (sb.w + space),
						 .y = y, .w = sb.w, .h = sb.h};
}

/* Function: sb_draw_stage_btns
 * -------------------------------------
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_draw_stage_btns(int code_size, float animation_limit)
{
	adjust_stage_buttons_position(code_size);
	g_stage_button_highlight = g_step_highlight_sources != 0 ||
	                           g_fast_highlight_sources != 0;
	g_stage_button_highlight_value = g_stage_button_highlight ?
		ha_get_value(animation_limit) : 0.0f;
	bool blocked = sb_chk_draw_blocked();
	bt_draw_iface_btn(stop, blocked, g_sfx_iface_hover);
	bt_draw_iface_btn(play, blocked, g_sfx_iface_hover);
	if (g_step_btns_avail == true){
		draw_stage_button(fast, FAST, blocked, g_sfx_iface_hover);
		draw_stage_button(step, STEP, blocked, g_sfx_iface_hover);
	}
}

void sb_set_highlight_source(ui_highlight_source_t source,
							int button_id,
							bool enabled)
{
	switch (button_id) {
	case STEP:
		g_step_highlight_sources = ui_highlight_source_set_enabled(
		    g_step_highlight_sources, source, enabled);
		break;
	case FAST:
		g_fast_highlight_sources = ui_highlight_source_set_enabled(
		    g_fast_highlight_sources, source, enabled);
		break;
	default:
		break;
	}
}

bool sb_get_button_highlight_progress(int button_id,
									  float *progress,
									  float animation_limit)
{
	bool highlighted = button_id == STEP ? g_step_highlight_sources != 0 :
	                    button_id == FAST ? g_fast_highlight_sources != 0 :
	                    false;
	if (progress == NULL || !highlighted || !isfinite(animation_limit) ||
	    animation_limit <= 0.0f) {
		return false;
	}
	*progress = ha_get_progress();
	return true;
}

/* Function: sb_draw_rst_btn
 * ----------------------------------------------------------------------------
 * This function draws the reset button that will be shown to clean the code
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_draw_rst_btn(void)
{
	if (rst_btn == NULL) return;
	bool blocked = sb_chk_draw_blocked();
	bt_draw_iface_btn(rst_btn, blocked, g_sfx_iface_hover);
}

static void sb_refresh_cached_label(sb_cached_label_t *label_cache)
{
	if (label_cache == NULL) return;
	uint64_t revision = l10n_revision();
	if (revision == 0 || label_cache->revision == revision ||
	    label_cache->failed_revision == revision) {
		return;
	}
	l10n_result_t label = l10n_lookup_key_for_language(
		l10n_current_language(), label_cache->key);
	if ((label.status != L10N_OK && label.status != L10N_FALLBACK) ||
	    label.text == NULL || label.text[0] == '\0') {
		label_cache->failed_revision = revision;
		const char *key_name = l10n_key_name(label_cache->key);
		fprintf(stderr, "Stage buttons: localized label '%s' is unavailable\n",
		        key_name != NULL ? key_name : "unknown");
		return;
	}
	texture_t *replacement = dw_create_text_tex(label.text, C_WHITE);
	if (replacement == NULL) {
		label_cache->failed_revision = revision;
		const char *key_name = l10n_key_name(label_cache->key);
		fprintf(stderr,
		        "Stage buttons: texture creation failed for localized label '%s'\n",
		        key_name != NULL ? key_name : "unknown");
		return;
	}
	dw_free_texture(label_cache->texture);
	label_cache->texture = replacement;
	label_cache->revision = revision;
	label_cache->failed_revision = 0;
}

static void sb_draw_cached_label(const SDL_Rect *button_rect,
	                             sb_cached_label_t *label_cache)
{
	if (button_rect == NULL || label_cache == NULL) return;
	sb_refresh_cached_label(label_cache);
	texture_t *texture = label_cache->texture;
	if (texture == NULL || texture->texture == NULL ||
	    texture->w <= 0 || texture->h <= 0 ||
	    button_rect->w <= 0 || button_rect->h <= 0) {
		return;
	}

	int text_height = ty_message_height();
	if (text_height <= 0 ||
	    (int64_t)texture->w * text_height > INT_MAX) {
		return;
	}
	int text_width = ax_get_texture_w_fit_h(text_height, texture);
	if (text_width <= 0) return;

	int64_t label_x = (int64_t)button_rect->x + button_rect->w +
	                  um_padding_horizontal();
	int logical_width = dm_get_logical_width();
	int64_t available_width = (int64_t)logical_width - label_x -
	                          SCREEN_BORDERS_OFS;
	if (logical_width <= 0 || label_x < 0 || label_x > INT_MAX ||
	    available_width <= 0) {
		return;
	}
	if (available_width > INT_MAX) available_width = INT_MAX;

	int label_height = text_height;
	int label_width = text_width;
	if (label_width > available_width) {
		label_height = (int)((int64_t)label_height * available_width /
		                     label_width);
		label_width = (int)available_width;
	}
	if (label_width <= 0 || label_height <= 0 ||
	    (int64_t)texture->w * label_height > INT_MAX) {
		return;
	}

	int64_t label_y = (int64_t)button_rect->y +
	                  ((int64_t)button_rect->h - label_height) / 2;
	int logical_height = dm_get_logical_height();
	if (label_y < 0 || label_y > INT_MAX || logical_height <= 0 ||
	    label_y + label_height > logical_height) {
		return;
	}
	SDL_Rect label_rect = {
		.x = (int)label_x,
		.y = (int)label_y,
		.w = label_width,
		.h = label_height
	};
	(void)dw_draw_texture_fit_h(label_rect, texture);
}

static void sb_destroy_cached_label(sb_cached_label_t *label_cache)
{
	if (label_cache == NULL) return;
	dw_free_texture(label_cache->texture);
	label_cache->texture = NULL;
	label_cache->revision = 0;
	label_cache->failed_revision = 0;
}

void sb_set_tutorial_review_btn_state(bool visible, bool blocked)
{
	tutorial_review_visible = visible;
	tutorial_review_blocked = blocked;
	if (tutorial_review_btn != NULL) {
		tutorial_review_btn->enabled = visible && !blocked &&
		                               !sb_chk_rst_esc_menu_active();
	}
}

void sb_draw_tutorial_review_btn(void)
{
	if (!tutorial_review_visible || tutorial_review_btn == NULL) return;
	bool blocked = tutorial_review_blocked;
	bool menu_blocked = sb_chk_rst_esc_menu_active();
	tutorial_review_btn->enabled = !blocked && !menu_blocked;
	bool draw_blocked = blocked || sb_chk_draw_blocked();
	(void)bt_draw_iface_btn(
		tutorial_review_btn, draw_blocked, g_sfx_iface_hover);
}

void sb_draw_hover_labels(void)
{
	if (sb_chk_draw_blocked()) return;

	if (rst_btn != NULL && rst_btn->enabled &&
	    bt_chk_hover_iface_btn(rst_btn)) {
		sb_draw_cached_label(&rst_btn->r, &reset_label);
	}

	if (tutorial_review_visible && !tutorial_review_blocked &&
	    tutorial_review_btn != NULL && tutorial_review_btn->enabled &&
	    bt_chk_hover_iface_btn(tutorial_review_btn)) {
		sb_draw_cached_label(&tutorial_review_btn->r, &tutorial_review_label);
	}
}

bool sb_chk_rel_tutorial_btn(void)
{
	return tutorial_review_visible && !tutorial_review_blocked &&
	       tutorial_review_btn != NULL &&
	       !sb_chk_rst_esc_menu_active() &&
	       bt_chk_rel_iface_btn(
	           tutorial_review_btn, g_sfx_iface_back_cancel);
}

void sb_destroy_tutorial_review_btn(void)
{
	free(tutorial_review_btn);
	tutorial_review_btn = NULL;
	sb_destroy_cached_label(&reset_label);
	sb_destroy_cached_label(&tutorial_review_label);
	dw_free_texture(tutorial_review_button);
	tutorial_review_button = NULL;
	tutorial_review_visible = false;
	tutorial_review_blocked = false;
	g_modal_input_blocked = false;
}

/* Function: sb_init_rst_btn
 * -----------------------------------------------------------------------------
 * This function initialises the reset button of the stage.
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_init_rst_btn(void)
{
	if (rst_btn == NULL){
		SDL_Rect r = get_rst_btn_box();
		rst_btn = bt_create_iface_btn(r, reset_button, true);
	}
	if (tutorial_review_btn == NULL && tutorial_review_button != NULL) {
		tutorial_review_btn = bt_create_iface_btn(
			get_tutorial_review_btn_box(), tutorial_review_button, true);
	}
	return;
}

/* Function: sb_chk_hov_rst_ret_btns
 * -----------------------------------------------------------------------------
 * Verifies if the player is above the rst or ret bths
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if inside that area
 */
bool sb_chk_hov_rst_ret_btns(void)
{
	int hov = false;

	if (bt_chk_hover_iface_btn(ret_btn) == true) {
		hov = true;
	} else if (bt_chk_hover_iface_btn(rst_btn) == true) {
		hov = true;
	} else if (tutorial_review_visible && tutorial_review_btn != NULL &&
	           bt_chk_hover_iface_btn(tutorial_review_btn)) {
		hov = true;
	}
	return hov;
}

/* Function: sb_chk_rel_rst_btn
 * -----------------------------------------------------------------------------
 * Verifies if the reset button has been clicked
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if button clicked, false if otherwise.
 */
bool sb_chk_rel_rst_btn(void)
{
	int rst = false;

	if(sb_chk_rst_esc_menu_active() == false){
		if (bt_chk_rel_iface_btn(rst_btn, g_sfx_menu) == true) {
			rst = true;
		}
	}
	return rst;
}

/* Function: sb_draw_ret_btn
 * ----------------------------------------------------------------------------
 * This function draws the return button that will be shown on several displays
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_draw_ret_btn(void)
{
	bt_draw_iface_btn(ret_btn, sb_chk_draw_blocked(), g_sfx_iface_hover);
}

/* Function: sb_init_ret_btns
 * -----------------------------------------------------------------------------
 * This function initialises the return button that is used and present in 
 * several stages.
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_init_ret_btn(void)
{
	if (ret_btn == NULL){
		SDL_Rect r = get_return_button_box();
		ret_btn = malloc(sizeof(iface_btn_t));
		ret_btn = bt_create_iface_btn(r, return_button, true);
	}
	return;
}

/* Function: sb_init_stage_btns
 * -----------------------------------------------------------------------------
 * Arguments:
 * 	None.
 *
 * Return:
 *	Void.
 */
void sb_init_stage_btns(void)
{
	SDL_Rect sb = sb_get_stage_btns();
	int hidden_y = get_hidden_stage_buttons_y();
	g_stage_buttons_visible = false;
	SDL_Rect r0 = {.x = sb.x, .y = hidden_y, .w = sb.w, .h = sb.h};
	
	stop = malloc(sizeof(iface_btn_t));
	stop = bt_create_iface_btn(r0, stop_button, true);

	int space =  get_ofs_space_stage_buttons();
	SDL_Rect r1 = {.x = sb.x + sb.w + space,
				   .y = hidden_y, 
				   .w = sb.w, 
				   .h = sb.h};

	step = malloc(sizeof(iface_btn_t));
	step = bt_create_iface_btn(r1, step_forward_button, true);
	
	SDL_Rect r2 = {.x = sb.x + 2*sb.w + 2*space, 
			       .y = hidden_y, 
				   .w = sb.w, 
				   .h = sb.h};

	play = malloc(sizeof(iface_btn_t));
	play = bt_create_iface_btn(r2, play_button, true);
	
	SDL_Rect r3 = {.x = sb.x + 3*sb.w + 3*space, 
				   .y = hidden_y, 
				   .w = sb.w, 
				   .h = sb.h};
	
	fast = malloc(sizeof(iface_btn_t));
	fast = bt_create_iface_btn(r3, fast_button, true);
	
	return;
}

/* Function: sb_chck_rel_ret_btn
 * -----------------------------------------------------------------------------
 * This function verifies if the player has clicked on the return button
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if button clicked, false if otherwise.
 */
bool sb_chck_rel_ret_btn(void)
{
	int ret = false;
	
	if(sb_chk_rst_esc_menu_active() == false){
		if (bt_chk_rel_iface_btn(ret_btn, g_sfx_iface_back_cancel) == true) {
			ret = true;
		}
	}
	return ret;
}

/* Function: sb_chk_click_stage_btn
 * ----------------------------------------------------------------------------
 * Verifies if a stage button was clicked
 *
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if button clicked, false if otherwise.
 */
bool sb_chk_click_stage_btn(void)
{
	int ret = false;
	if (sb_chk_rst_esc_menu_active() == false){
		if (bt_chk_mouse_click_iface_btn(stop) == true ||
			bt_chk_mouse_click_iface_btn(play) == true){
			ret = true;
		}
		else if (g_step_btns_avail == true && 
				 (bt_chk_mouse_click_iface_btn(fast) == true ||
				  bt_chk_mouse_click_iface_btn(step) == true)){
			ret = true;	
		}
	}
	return ret;
}

/* Function: identify_clicked_stage_button
 * -------------------------------------
 * Arguments:
 * 	None.
 *
 * Return:
 *	true if released in stage button, false if otherwise.
 */
int identify_clicked_stage_button(void)
{
	int clicked_button = INVALID;
	
	if (bt_chk_mouse_click_iface_btn(stop) == true){
		clicked_button = STOP;
	} else if (bt_chk_mouse_click_iface_btn(fast) == true && 
			   g_step_btns_avail == true){
		clicked_button = FAST;
	} else if (bt_chk_mouse_click_iface_btn(play) == true){
		clicked_button = PLAY;
	} else if (bt_chk_mouse_click_iface_btn(step) == true &&
			   g_step_btns_avail == true){
		clicked_button = STEP;
	}
	return clicked_button;
}


