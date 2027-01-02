#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "game_mechanics_mc.h"
#include "ui/run_result_rr.h"
#include "tutorial_tr.h"
#include "tutorial_tr_internal.h"
#include "aux.h"
#include "ui/button_bt.h"
#include "ui/reset_menu_rm.h"
#include "ui/escape_menu_em.h"
#include "ui/instruction_feedback_if.h"
#include "ui/tutorial_review_trv.h"
#include "ui/typography_ty.h"
#include "ui/ui_metrics_um.h"
#include "stages.h"
#include "code_window_cw.h"
#include "code_program_cp.h"
#include "code_interaction_ci.h"
#include "code_edit_ce.h"
#include "instruction_window_iw.h"
#include "instruction_layout_il.h"
#include "buffers_bf.h"
#include "registers_rg.h"
#include "file_fl.h"
#include "dimensions_dm.h"
#include "draw_dw.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "levels_lv.h"
#include "mouse_ms.h"
#include "arrow_ar.h"
#include "immediates_im.h"
#include "electron_fx.h"
#include "text_tx.h"
#include "media/audio_au.h"
#include "localization_l10n.h"
#include "gameplay/win_condition_wc.h"
#include "gameplay/operand_highlights_oh.h"
#include "gameplay/highlight_animation_ha.h"
#include "gameplay/validation_vd.h"
#include "test_production_font.h"

#define TEST_LEVEL LV_LEVEL_13

typedef struct draw_record_t {
	int calls;
	bool blocked;
	int status;
} draw_record_t;

static bool reset_menu_active;
static bool escape_active;
static bool feedback_active;
static int operation;
static bool run_ended;
static bool satisfied;
static bool step_ended;
static bool stage_clicked;
static int test_clicked_button;
static bool return_released;
static bool code_clicked;
static ci_action_t code_action;
static code_line_t held_line_fixture;
static int code_size;

static int identify_calls;
static int stage_click_checks;
static int return_checks;
static int reset_handler_calls;
static int edit_calls;
static bool edit_saw_left_press;
static int sort_calls;
static int start_calls;
static bool last_start_play;
static int run_calls;
static int win_flag_sets;
static int unlock_calls;
static int save_calls;
static int reset_level_calls;
static int tooltip_draws;
static int label_texture_create_calls;
static bool fail_label_texture_creation;
static char last_label_text[128];
static SDL_Rect last_tooltip_rect;
static draw_record_t ret_draw;
static draw_record_t rst_draw;
static draw_record_t review_draw;
static draw_record_t play_draw;

static iface_btn_t *recorded_ret;
static iface_btn_t *recorded_rst;
static iface_btn_t *recorded_review;
static iface_btn_t *recorded_play;

static int test_draw_iface_btn(iface_btn_t *button, bool blocked,
                               Mix_Chunk *hover_sound)
{
	int status = bt_draw_iface_btn(button, blocked, hover_sound);
	draw_record_t *record = button == recorded_ret ? &ret_draw :
	                        button == recorded_rst ? &rst_draw :
	                        button == recorded_review ? &review_draw :
	                        button == recorded_play ? &play_draw : NULL;
	if (record != NULL) {
		record->calls++;
		record->blocked = blocked;
		record->status = status;
	}
	return status;
}

static int test_draw_tooltip(SDL_Rect rect, texture_t *texture)
{
	tooltip_draws++;
	last_tooltip_rect = rect;
	return dw_draw_texture_fit_h(rect, texture);
}

static texture_t *test_create_stage_label_texture(const char *text,
	                                               SDL_Color color)
{
	label_texture_create_calls++;
	if (text != NULL) {
		snprintf(last_label_text, sizeof(last_label_text), "%s", text);
	}
	if (fail_label_texture_creation) return NULL;
	return dw_create_text_tex(text, color);
}

#define rm_chk_rst_menu_state() reset_menu_active
#define em_get_escape_state() escape_active
#define bt_draw_iface_btn test_draw_iface_btn
#define dw_draw_texture_fit_h test_draw_tooltip
#define dw_create_text_tex test_create_stage_label_texture
#include "../source/stage_buttons_sb.c"
#undef dw_create_text_tex
#undef bt_draw_iface_btn
#undef dw_draw_texture_fit_h

static fx_electron_t *test_electron_create(SDL_Renderer *renderer, int width,
                                           int height, const char *path)
{
	(void)renderer;
	(void)width;
	(void)height;
	(void)path;
	return NULL;
}

static void test_electron_update(fx_electron_t *electron, float delta)
{
	(void)electron;
	(void)delta;
}

static void test_electron_render(fx_electron_t *electron,
                                 SDL_Renderer *renderer)
{
	(void)electron;
	(void)renderer;
}

static void test_electron_destroy(fx_electron_t *electron)
{
	(void)electron;
}

static void test_start_execution(bool play)
{
	start_calls++;
	last_start_play = play;
}

static ci_action_t test_translate_hits(const ci_hit_results_t *hits)
{
	edit_calls++;
	edit_saw_left_press = hits->left_pressed;
	return code_action;
}

static void test_set_operation(int operation_id)
{
	operation = operation_id;
	if (operation_id == MC_WIN) win_flag_sets++;
}

static void test_unlock(int player_id, int level_id)
{
	(void)player_id;
	assert(level_id == TEST_LEVEL + 1);
	unlock_calls++;
}

static void test_save_level(int player_id, int level_id)
{
	(void)player_id;
	assert(level_id == TEST_LEVEL);
	save_calls++;
}

static void test_level_id(int level_id)
{
	assert(level_id == TEST_LEVEL);
}

static void test_animation_limit(float limit)
{
	assert(isfinite(limit));
}

static void test_hold_line(code_line_t *line)
{
	assert(line == NULL || line == &held_line_fixture);
}

#define SDL_GetTicks64() ((Uint64)0)
#define fx_electron_create test_electron_create
#define fx_electron_update test_electron_update
#define fx_electron_render test_electron_render
#define aa_electron_fx_destroy test_electron_destroy
#define sb_chck_rel_ret_btn() (++return_checks, return_released)
#define sb_chk_click_stage_btn() (++stage_click_checks, stage_clicked)
#define identify_clicked_stage_button() (++identify_calls, test_clicked_button)
#define rm_chk_rst_menu_btns(active) ((void)(active), ++reset_handler_calls, false)
#define rm_set_rst_menu(active) ((void)(reset_menu_active = (active)))
#define rm_render_rst_menu(active) ((void)(active))
#define em_render_escape_menu(active) ((void)(active))
#define ifb_update(enabled) ((void)(enabled), feedback_active)
#define ifb_is_active() feedback_active
#define ifb_draw() ((void)0)
#define rr_update(operation_id) ((void)(operation_id), RUN_RESULT_ACTION_NONE)
#define rr_reset_state() ((void)0)
#define rr_render(operation_id) ((void)(operation_id))
#define mc_get_operation_flag() (operation)
#define mc_set_operation_flag test_set_operation
#define mc_get_run_ended() (run_ended)
#define mc_set_run_ended(state) ((void)(run_ended = (state)))
#define mc_get_step_ended() (step_ended)
#define mc_start_execution test_start_execution
#define mc_run_code() ((void)++run_calls)
#define mc_reset_invalid_operation_flag() ((void)(operation = NO_OPERATION))
#define mc_reset_avatar() ((void)++reset_level_calls)
#define mc_draw_avatar() ((void)0)
#define wc_is_satisfied() (satisfied)
#define wc_reset_expected_output() ((void)0)
#define wc_reset_condition() ((void)(satisfied = false))
#define bf_set_win_condition() ((void)0)
#define bf_reset_win_condition() ((void)0)
#define bf_reset_input_list() ((void)0)
#define bf_reset_output_list() ((void)0)
#define bf_draw_buffers test_animation_limit
#define rg_reset_register_values() ((void)0)
#define rg_reset_ibox() ((void)0)
#define rg_reset_obox() ((void)0)
#define rg_reset_rflags() ((void)0)
#define rg_draw_registers test_animation_limit
#define oh_clear() ((void)0)
#define cw_reset_code_execution() ((void)0)
#define cw_sort_code() ((void)++sort_calls)
#define cw_get_code_program() ((code_program_t *)NULL)
#define cw_chk_click_code_op() false
#define cw_chk_click_code() (code_clicked)
#define cw_chk_rclick_code() false
#define cw_get_clicked_code() (&held_line_fixture)
#define cw_draw_code_window() ((void)0)
#define cw_get_challenge_highlight_limit() ((float)dw_get_animation_limit())
#define cp_count(program) ((void)(program), code_size)
#define cp_contains(program, line) ((void)(program), (void)(line), true)
#define ce_has_pending_operand(program, kind) ((void)(program), (void)(kind), false)
#define ci_translate_hits test_translate_hits
#define iw_chk_click_ins() false
#define iw_draw_ins_box() ((void)0)
#define lv_is_code_editable() true
#define lv_set_hold_line test_hold_line
#define lv_prepare_level_frame(level_id, operation_id) \
	((void)(level_id), (void)(operation_id))
#define lv_level_drawings test_level_id
#define lv_upd_level_assets test_level_id
#define im_draw_imm test_animation_limit
#define ar_display_arrow(arrow, limit) ((void)(arrow), (void)(limit))
#define ar_hide_execution_arrow() ((void)0)
#define ar_reset_execution_arrow() ((void)0)
#define ax_set_fast_move_delta(fast) ((void)(fast))
#define ax_set_arrow_mdelta(fast) ((void)(fast))
#define fl_enable_next_level test_unlock
#define fl_save_level test_save_level
/* Validation always passes here; it is exercised by tutorial_execution_test. */
#define wc_get_condition(config) ((void)(config), true)
#define vd_begin(session, request) \
	((void)(request), (session)->status = VD_PASSED)
#define vd_advance(session, quota) ((void)(quota), (session)->status)
#include "../source/stages.c"

static const char review_fixture[] =
	"[tutorial]\nformat = 1\n[first]\nreview = 1\npriority = 0\n"
	"when.code_size = 0\nheader = none\n"
	"text.en_begin\nFirst concept\ntext.en_end\n"
	"text.es_begin\nPrimer concepto\ntext.es_end\n";
static const char unreviewable_fixture[] =
	"[tutorial]\nformat = 1\n[first]\npriority = 0\n"
	"when.code_size = 0\nheader = none\n"
	"text.en_begin\nFirst concept\ntext.en_end\n"
	"text.es_begin\nPrimer concepto\ntext.es_end\n";

static void load_fixture(const char *text)
{
	FILE *fixture = tmpfile();
	assert(fixture != NULL);
	size_t length = strlen(text);
	assert(fwrite(text, 1, length, fixture) == length);
	rewind(fixture);
	assert(tr_load_tutorial_stream_for_testing(fixture, "review-stage"));
	assert(fclose(fixture) == 0);
}

static SDL_Point center(SDL_Rect rect)
{
	return (SDL_Point){.x = rect.x + rect.w / 2, .y = rect.y + rect.h / 2};
}

static void hover_at(SDL_Rect rect)
{
	ms_reset_mouse_values();
	SDL_Point point = center(rect);
	SDL_Event motion = {0};
	motion.type = SDL_MOUSEMOTION;
	motion.motion.x = point.x;
	motion.motion.y = point.y;
	ms_mouse_motion_handler(motion);
}

static int frame(void);

static void click_at(SDL_Rect rect)
{
	hover_at(rect);
	SDL_Point point = center(rect);
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_PRESSED;
	event.button.x = point.x;
	event.button.y = point.y;
	ms_mouse_button_handler(event);
	assert(frame() == LV_PLAY_LEVEL);
	ms_clear_mouse_values();
	event.type = SDL_MOUSEBUTTONUP;
	event.button.state = SDL_RELEASED;
	ms_mouse_button_handler(event);
	assert(frame() == LV_PLAY_LEVEL);
}

static void no_pointer(void)
{
	ms_reset_mouse_values();
}

static int frame(void)
{
	memset(&ret_draw, 0, sizeof(ret_draw));
	memset(&rst_draw, 0, sizeof(rst_draw));
	memset(&review_draw, 0, sizeof(review_draw));
	memset(&play_draw, 0, sizeof(play_draw));
	tooltip_draws = 0;
	return stage_level(TEST_LEVEL);
}

static void reset_counters(void)
{
	identify_calls = 0;
	stage_click_checks = 0;
	return_checks = 0;
	reset_handler_calls = 0;
	edit_calls = 0;
	edit_saw_left_press = false;
	sort_calls = 0;
	start_calls = 0;
	run_calls = 0;
	win_flag_sets = 0;
	unlock_calls = 0;
	save_calls = 0;
	reset_level_calls = 0;
}

static void reset_world(void)
{
	reset_menu_active = false;
	escape_active = false;
	feedback_active = false;
	operation = NO_OPERATION;
	run_ended = false;
	satisfied = false;
	step_ended = true;
	stage_clicked = false;
	test_clicked_button = INVALID;
	return_released = false;
	code_clicked = false;
	code_action = CI_ACTION_NONE;
	no_pointer();
	reset_counters();
}

static void click_stage_button(int button)
{
	no_pointer();
	stage_clicked = true;
	test_clicked_button = button;
	assert(frame() == LV_PLAY_LEVEL);
	stage_clicked = false;
	test_clicked_button = INVALID;
}

static void stop_execution(void)
{
	click_stage_button(STOP);
	operation = NO_OPERATION;
	run_ended = false;
	satisfied = false;
	reset_counters();
}

static void open_review(void)
{
	assert(!trv_is_active(g_tutorial_review));
	click_at(tutorial_review_btn->r);
	assert(trv_is_active(g_tutorial_review));
	assert(tr_is_review_suspended());
	assert(!ms_left_pressed() && !ms_left_released());
}

static SDL_Rect review_close_rect(void)
{
	int page = -1, total = -1;
	SDL_Rect frame_rect, body, previous, next, close;
	const tx_styled_text_t *text = NULL;
	assert(trv_get_state_for_testing(g_tutorial_review, &page, &total,
	                                 &frame_rect, &body, &previous, &next,
	                                 &close, &text));
	return close;
}

/* Background work that must not run while review owns the frame. */
static void assert_background_idle(void)
{
	assert(identify_calls == 0 && stage_click_checks == 0);
	assert(return_checks == 0 && reset_handler_calls == 0);
	assert(edit_calls == 0 && sort_calls == 0);
	assert(start_calls == 0 && run_calls == 0);
	assert(win_flag_sets == 0 && unlock_calls == 0 && save_calls == 0);
	assert(reset_level_calls == 0);
}

static void drive_owned_frames_with_pending_actions(void)
{
	reset_counters();
	stage_clicked = true;
	test_clicked_button = STOP;
	return_released = true;
	code_clicked = true;
	code_action = CI_ACTION_SELECT_CODE_LINE;
	run_ended = true;
	satisfied = true;
	for (int index = 0; index < 3; index++) {
		click_at(rst_btn->r);
		assert(trv_owns_frame(g_tutorial_review) == false);
		assert(trv_is_active(g_tutorial_review));
	}
	assert(operation == NO_OPERATION);
	assert(!reset_menu_active);
	assert_background_idle();
}

static void clear_pending_actions(void)
{
	stage_clicked = false;
	test_clicked_button = INVALID;
	return_released = false;
	code_clicked = false;
	code_action = CI_ACTION_NONE;
	run_ended = false;
	satisfied = false;
}

static void test_review_owns_running_execution(void)
{
	reset_world();
	click_stage_button(PLAY);
	assert(identify_calls == 1 && run_calls == 1);
	assert(start_calls == 1 && last_start_play);
	open_review();
	drive_owned_frames_with_pending_actions();

	SDL_Rect close = review_close_rect();
	clear_pending_actions();
	reset_counters();
	click_at(close);
	assert(!trv_is_active(g_tutorial_review));
	assert_background_idle();
	assert(!tr_is_review_suspended());

	/* The PLAY run resumes once per frame from preserved flags. */
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	assert(run_calls == 1 && start_calls == 1 && last_start_play);
	assert(edit_calls == 0 && sort_calls == 1);

	/* A pending win waits for review and is then detected exactly once,
	 * proving step_fst survived the review frames. */
	open_review();
	run_ended = true;
	satisfied = true;
	reset_counters();
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	assert(win_flag_sets == 0 && unlock_calls == 0);
	assert(stages_handle_tutorial_review_escape());
	assert(!trv_is_active(g_tutorial_review));
	assert(frame() == LV_PLAY_LEVEL);
	assert_background_idle();
	assert(frame() == LV_PLAY_LEVEL);
	assert(run_calls == 1 && win_flag_sets == 1 && unlock_calls == 1);
	assert(operation == MC_WIN);
	stop_execution();
}

static void test_completed_step_is_not_repeated(void)
{
	reset_world();
	step_ended = true;
	click_stage_button(STEP);
	assert(run_calls == 1);
	open_review();
	reset_counters();
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	assert(stages_handle_tutorial_review_escape());
	assert(frame() == LV_PLAY_LEVEL);
	assert_background_idle();
	assert(frame() == LV_PLAY_LEVEL);
	assert(frame() == LV_PLAY_LEVEL);
	assert(run_calls == 0 && edit_calls == 0);
	assert(start_calls == 2 && !last_start_play);

	/* A STEP still in progress continues once per resumed frame. */
	step_ended = false;
	click_stage_button(STEP);
	assert(run_calls == 1);
	open_review();
	reset_counters();
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	assert(run_calls == 0);
	click_at(review_close_rect());
	assert(run_calls == 0);
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	assert(run_calls == 1);
	step_ended = true;
	stop_execution();
}

static void assert_open_refused(void)
{
	reset_counters();
	hover_at(tutorial_review_btn->r);
	SDL_Point point = center(tutorial_review_btn->r);
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_PRESSED;
	event.button.x = point.x;
	event.button.y = point.y;
	ms_mouse_button_handler(event);
	assert(frame() == LV_PLAY_LEVEL);
	assert(!trv_is_active(g_tutorial_review));
	assert(!edit_saw_left_press);
	ms_clear_mouse_values();
	reset_counters();
	event.type = SDL_MOUSEBUTTONUP;
	event.button.state = SDL_RELEASED;
	ms_mouse_button_handler(event);
	assert(frame() == LV_PLAY_LEVEL);
	assert(!trv_is_active(g_tutorial_review));
	assert(!tr_is_review_suspended());
	assert(!tutorial_review_btn->enabled);
	assert(review_draw.calls == 1 && review_draw.blocked);
	assert(tooltip_draws == 0);
	assert(edit_calls == 0 || !edit_saw_left_press);
	assert(identify_calls == 0 && unlock_calls == 0);
}

static void test_open_refused_by_blockers(void)
{
	reset_world();
	reset_menu_active = true;
	assert_open_refused();
	reset_menu_active = false;

	escape_active = true;
	assert_open_refused();
	escape_active = false;

	operation = OUTPUT_BUFFER_INCOMPLETE;
	assert(rr_is_valid_operation(operation));
	assert_open_refused();
	operation = NO_OPERATION;

	feedback_active = true;
	assert_open_refused();
	assert(edit_calls == 0 && start_calls == 0);
	feedback_active = false;

	code_clicked = true;
	code_action = CI_ACTION_SELECT_CODE_LINE;
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	code_clicked = false;
	code_action = CI_ACTION_NONE;
	assert_open_refused();
	assert(edit_calls == 1 && !edit_saw_left_press);
	code_action = CI_ACTION_RELEASE_HELD_LINE;
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
	code_action = CI_ACTION_NONE;
	reset_counters();
	open_review();
	assert(stages_handle_tutorial_review_escape());
	assert(frame() == LV_PLAY_LEVEL);
	no_pointer();
	assert(frame() == LV_PLAY_LEVEL);
}

static void assert_hidden_and_inert(void)
{
	reset_counters();
	hover_at(tutorial_review_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(review_draw.calls == 0 && tooltip_draws == 0);
	click_at(tutorial_review_btn->r);
	assert(!trv_is_active(g_tutorial_review));
	assert(!tr_is_review_suspended());
	assert(!sb_chk_rel_tutorial_btn());
}

static void test_hidden_without_reviewable_tutorial(void)
{
	reset_world();
	tr_set_tutorials_enabled(false);
	assert_hidden_and_inert();
	tr_set_tutorials_enabled(true);

	trv_clear(g_tutorial_review);
	load_fixture(unreviewable_fixture);
	assert(tr_get_reviewable_step_count() == 0);
	assert_hidden_and_inert();
	trv_clear(g_tutorial_review);
	load_fixture(review_fixture);
	assert(tr_get_reviewable_step_count() == 1);
}

static void test_background_controls_inert_during_review(void)
{
	reset_world();
	g_stage_buttons_visible = true;
	sb_handle_screen_resize();
	hover_at(play->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(play_draw.calls == 1 && play_draw.status == BTN_HOVER);
	hover_at(rst_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(rst_draw.calls == 1 && !rst_draw.blocked);
	assert(rst_draw.status == BTN_HOVER);
	hover_at(tutorial_review_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(review_draw.status == BTN_HOVER && tooltip_draws == 1);

	open_review();
	reset_counters();
	const SDL_Rect targets[] = {
		rst_btn->r, ret_btn->r, tutorial_review_btn->r, play->r
	};
	draw_record_t *records[] = {&rst_draw, &ret_draw, &review_draw, &play_draw};
	for (size_t index = 0; index < 4; index++) {
		hover_at(targets[index]);
		assert(bt_chk_hover_iface_btn(
			index == 0 ? rst_btn : index == 1 ? ret_btn :
			index == 2 ? tutorial_review_btn : play));
		assert(frame() == LV_PLAY_LEVEL);
		assert(records[index]->calls == 1);
		assert(records[index]->blocked);
		assert(records[index]->status != BTN_HOVER);
		assert(tooltip_draws == 0);
		click_at(targets[index]);
		assert(trv_is_active(g_tutorial_review));
		assert(!ms_left_pressed() && !ms_left_released());
		assert_background_idle();
	}
	assert(tutorial_review_blocked && !tutorial_review_btn->enabled);
	SDL_Point point = center(rst_btn->r);
	SDL_Event held = {0};
	held.type = SDL_MOUSEBUTTONDOWN;
	held.button.button = SDL_BUTTON_LEFT;
	held.button.state = SDL_PRESSED;
	held.button.x = point.x;
	held.button.y = point.y;
	ms_mouse_button_handler(held);
	assert(frame() == LV_PLAY_LEVEL);
	ms_clear_mouse_values();
	/* The closing frame is still owned, so it stays inert too. */
	assert(stages_handle_tutorial_review_escape());
	assert(frame() == LV_PLAY_LEVEL);
	assert(rst_draw.blocked && rst_draw.status != BTN_HOVER);
	assert_background_idle();
	ms_clear_mouse_values();
	held.type = SDL_MOUSEBUTTONUP;
	held.button.state = SDL_RELEASED;
	ms_mouse_button_handler(held);
	assert(!ms_left_released());
	assert(!sb_chk_rel_rst_btn() && !sb_chck_rel_ret_btn());
	hover_at(rst_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(!rst_draw.blocked && rst_draw.status == BTN_HOVER);
}

static void test_review_button_geometry(void)
{
	for (int pass = 0; pass < 2; pass++) {
		if (pass == 1) {
			ret_btn->r = (SDL_Rect){0};
			rst_btn->r = (SDL_Rect){0};
			tutorial_review_btn->r = (SDL_Rect){0};
			sb_handle_screen_resize();
		}
		SDL_Rect ret = ret_btn->r;
		SDL_Rect rst = rst_btn->r;
		SDL_Rect review = tutorial_review_btn->r;
		assert(rst.w > 0 && rst.h > 0);
		assert(review.x == rst.x && review.w == rst.w && review.h == rst.h);
		int reset_to_return = ret.y - (rst.y + rst.h);
		int review_to_reset = rst.y - (review.y + review.h);
		assert(reset_to_return > 0);
		assert(review_to_reset == reset_to_return);
		assert(review.y >= 0);
	}
}

static void draw_reset_button(void)
{
	memset(&rst_draw, 0, sizeof(rst_draw));
	tooltip_draws = 0;
	sb_draw_rst_btn();
	assert(tooltip_draws == 0);
	sb_draw_hover_labels();
}

static void draw_review_button(void)
{
	memset(&review_draw, 0, sizeof(review_draw));
	tooltip_draws = 0;
	sb_draw_tutorial_review_btn();
	assert(tooltip_draws == 0);
	sb_draw_hover_labels();
}

static void test_stage_button_hover_labels(void)
{
	sb_destroy_cached_label(&reset_label);
	sb_destroy_cached_label(&tutorial_review_label);
	sb_cached_label_t partial_label = {
		.key = L10N_KEY_STAGE_BUTTON_RESET,
		.revision = 3,
		.failed_revision = 4
	};
	sb_destroy_cached_label(&partial_label);
	sb_destroy_cached_label(NULL);
	assert(partial_label.texture == NULL && partial_label.revision == 0 &&
	       partial_label.failed_revision == 0);
	assert(reset_label.texture == NULL && reset_label.revision == 0 &&
	       reset_label.failed_revision == 0);
	assert(tutorial_review_label.texture == NULL &&
	       tutorial_review_label.revision == 0 &&
	       tutorial_review_label.failed_revision == 0);
	assert(l10n_current_language() == L10N_ENGLISH);

	int attempts = label_texture_create_calls;
	no_pointer();
	draw_reset_button();
	assert(label_texture_create_calls == attempts && tooltip_draws == 0);

	hover_at(rst_btn->r);
	draw_reset_button();
	assert(rst_draw.calls == 1 && !rst_draw.blocked);
	assert(label_texture_create_calls == attempts + 1);
	assert(strcmp(last_label_text, "RESTART LEVEL") == 0);
	assert(reset_label.key == L10N_KEY_STAGE_BUTTON_RESET);
	assert(reset_label.texture != NULL &&
	       reset_label.revision == l10n_revision());
	assert(tooltip_draws == 1);

	no_pointer();
	draw_reset_button();
	assert(tooltip_draws == 0);

	sb_set_tutorial_review_btn_state(true, false);
	hover_at(tutorial_review_btn->r);
	draw_review_button();
	assert(review_draw.calls == 1 && !review_draw.blocked);
	assert(strcmp(last_label_text, "SHOW TUTORIAL") == 0);
	assert(tutorial_review_label.key == L10N_KEY_TUTORIAL_REVIEW_SHOW);
	assert(tutorial_review_label.texture != NULL &&
	       tutorial_review_label.revision == l10n_revision());
	assert(tooltip_draws == 1);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(strcmp(last_label_text, "REINICIAR NIVEL") == 0);
	assert(reset_label.revision == l10n_revision());
	hover_at(tutorial_review_btn->r);
	draw_review_button();
	assert(strcmp(last_label_text, "MOSTRAR TUTORIAL") == 0);
	assert(tutorial_review_label.revision == l10n_revision());
	texture_t *valid_reset_label = reset_label.texture;

	fail_label_texture_creation = true;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	hover_at(rst_btn->r);
	attempts = label_texture_create_calls;
	draw_reset_button();
	assert(label_texture_create_calls == attempts + 1);
	assert(reset_label.texture == valid_reset_label);
	assert(reset_label.failed_revision == l10n_revision());
	assert(reset_label.revision != l10n_revision());
	draw_reset_button();
	assert(label_texture_create_calls == attempts + 1);
	assert(reset_label.texture == valid_reset_label);
	fail_label_texture_creation = false;

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	hover_at(rst_btn->r);
	attempts = label_texture_create_calls;
	draw_reset_button();
	assert(label_texture_create_calls == attempts + 1);
	assert(strcmp(last_label_text, "REINICIAR NIVEL") == 0);
	assert(reset_label.revision == l10n_revision());
	assert(reset_label.failed_revision == 0);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	hover_at(rst_btn->r);
	draw_reset_button();
	SDL_Rect original_rect = rst_btn->r;
	SDL_Rect moved_rect = {
		.x = 280,
		.y = 420,
		.w = original_rect.w,
		.h = original_rect.h
	};
	rst_btn->r = moved_rect;
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(tooltip_draws == 1);
	assert(last_tooltip_rect.x ==
	       moved_rect.x + moved_rect.w + um_padding_horizontal());
	assert(last_tooltip_rect.y ==
	       moved_rect.y + (moved_rect.h - last_tooltip_rect.h) / 2);

	int natural_width = ax_get_texture_w_fit_h(
		ty_message_height(), reset_label.texture);
	assert(natural_width > 2);
	int available_width = natural_width / 2;
	SDL_Rect fitted_rect = moved_rect;
	fitted_rect.x = dm_get_logical_width() - fitted_rect.w -
	                um_padding_horizontal() - SCREEN_BORDERS_OFS -
	                available_width;
	rst_btn->r = fitted_rect;
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(last_tooltip_rect.w == available_width);
	assert(last_tooltip_rect.h ==
	       ty_message_height() * available_width / natural_width);

	SDL_Rect zero_width_rect = rst_btn->r;
	zero_width_rect.x = dm_get_logical_width() - zero_width_rect.w -
	                    um_padding_horizontal() - SCREEN_BORDERS_OFS;
	rst_btn->r = zero_width_rect;
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(tooltip_draws == 0);
	SDL_Rect negative_width_rect = rst_btn->r;
	negative_width_rect.x = dm_get_logical_width() - negative_width_rect.w;
	rst_btn->r = negative_width_rect;
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(tooltip_draws == 0);
	rst_btn->r = original_rect;

	rst_btn->enabled = false;
	hover_at(rst_btn->r);
	draw_reset_button();
	assert(tooltip_draws == 0);
	rst_btn->enabled = true;

	hover_at(rst_btn->r);
	reset_menu_active = true;
	draw_reset_button();
	assert(rst_draw.blocked && tooltip_draws == 0);
	reset_menu_active = false;
	escape_active = true;
	draw_reset_button();
	assert(rst_draw.blocked && tooltip_draws == 0);
	escape_active = false;
	sb_set_modal_input_blocked(true);
	draw_reset_button();
	assert(rst_draw.blocked && tooltip_draws == 0);
	sb_set_modal_input_blocked(false);

	reset_world();
	feedback_active = true;
	hover_at(rst_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(rst_draw.blocked && tooltip_draws == 0);

	reset_world();
	operation = MC_WIN;
	hover_at(rst_btn->r);
	assert(frame() == LV_PLAY_LEVEL);
	assert(rst_draw.blocked && tooltip_draws == 0);

	reset_world();
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	sb_set_tutorial_review_btn_state(false, false);
}

static void test_review_navigation_cycle(void)
{
	reset_world();
	trv_clear(g_tutorial_review);
	load_fixture(
		"[tutorial]\nformat = 1\n[first]\nreview = 1\nheader = none\n"
		"text.en_begin\nFirst concept\ntext.en_end\n"
		"text.es_begin\nPrimer concepto\ntext.es_end\n"
		"[second]\nreview = 1\nheader = none\n"
		"text.en_begin\nSecond concept\ntext.en_end\n"
		"text.es_begin\nSegundo concepto\ntext.es_end\n");
	open_review();
	int page = -1;
	SDL_Rect next;
	assert(trv_get_state_for_testing(g_tutorial_review, &page, NULL,
	                                 NULL, NULL, NULL, &next, NULL, NULL));
	assert(page == 0);
	reset_counters();
	click_at(next);
	assert(trv_get_state_for_testing(g_tutorial_review, &page, NULL,
	                                 NULL, NULL, NULL, NULL, NULL, NULL));
	assert(page == 1);
	assert_background_idle();
	click_at(review_close_rect());
	assert(!trv_is_active(g_tutorial_review));
	assert(!ms_left_released());
	assert_background_idle();
	trv_clear(g_tutorial_review);
	load_fixture(review_fixture);
}

int main(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
		0, dm_get_logical_width(), dm_get_logical_height(), 32,
		SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);

	texture_t *icon = dw_create_text_tex("R", C_WHITE);
	assert(icon != NULL);
	return_button = reset_button = tutorial_review_button = icon;
	stop_button = fast_button = play_button = step_forward_button = icon;
	sb_init_ret_btn();
	sb_init_rst_btn();
	sb_init_stage_btns();
	assert(ret_btn != NULL && rst_btn != NULL && tutorial_review_btn != NULL);
	recorded_ret = ret_btn;
	recorded_rst = rst_btn;
	recorded_review = tutorial_review_btn;
	recorded_play = play;
	code_size = 1;

	tr_set_tutorials_enabled(true);
	load_fixture(review_fixture);
	assert(tr_get_reviewable_step_count() == 1);
	g_tutorial_review = trv_create();
	assert(g_tutorial_review != NULL);

	test_review_button_geometry();
	test_stage_button_hover_labels();
	test_review_navigation_cycle();
	test_review_owns_running_execution();
	test_completed_step_is_not_repeated();
	test_open_refused_by_blockers();
	test_hidden_without_reviewable_tutorial();
	test_background_controls_inert_during_review();

	stages_destroy_tutorial_review();
	assert(g_tutorial_review == NULL);
	tr_clear();
	free(stop);
	free(step);
	free(play);
	free(fast);
	free(ret_btn);
	free(rst_btn);
	sb_destroy_tutorial_review_btn();
	assert(reset_label.texture == NULL && reset_label.revision == 0 &&
	       reset_label.failed_revision == 0);
	assert(tutorial_review_label.texture == NULL &&
	       tutorial_review_label.revision == 0 &&
	       tutorial_review_label.failed_revision == 0);
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("tutorial review stage tests passed");
	return 0;
}
