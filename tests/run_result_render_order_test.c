#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "game_mechanics_mc.h"
#include "localization_l10n.h"
#include "ui/run_result_rr.h"
#include "tutorial_tr.h"
#include "aux.h"
#include "ui/button_bt.h"
#include "ui/reset_menu_rm.h"
#include "ui/escape_menu_em.h"
#include "stages.h"
#include "code_window_cw.h"
#include "instruction_window_iw.h"
#include "instruction_layout_il.h"
#include "buffers_bf.h"
#include "registers_rg.h"
#include "file_fl.h"
#include "dimensions_dm.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "levels_lv.h"
#include "mouse_ms.h"
#include "arrow_ar.h"
#include "immediates_im.h"
#include "electron_fx.h"
#include "text_tx.h"
#include "gameplay/win_condition_wc.h"
#include "gameplay/operand_highlights_oh.h"
#include "gameplay/highlight_animation_ha.h"
#include "gameplay/level_presentation_lp.h"

enum draw_event {
	DRAW_FRAME,
	DRAW_INSTRUCTIONS,
	DRAW_CODE,
	DRAW_CONTROLS,
	DRAW_IMMEDIATES,
	DRAW_EXECUTION_ARROW,
	DRAW_BUFFERS,
	DRAW_REGISTERS,
	DRAW_AVATAR,
	DRAW_RETURN,
	DRAW_RESET,
	DRAW_LEVEL_UI,
	DRAW_FLAG_BOXES,
	DRAW_TUTORIAL,
	DRAW_HOVER_LABELS,
	DRAW_RESULT_BOX,
	DRAW_RESULT_MESSAGE,
	DRAW_RESULT_BACK,
	DRAW_RESULT_CONTINUE,
	DRAW_RESULT_INSPECT
};

static enum draw_event events[32];
static size_t event_count;
static bool escape_active;
static void draw_level(int level);
static int draw_result_button(iface_btn_t *button);
static tx_styled_text_t *test_create_styled_text(
	SDL_Rect content, int text_height, const char *message,
	const tx_styled_text_options_t *options,
	tx_text_layout_info_t *layout_info);
static void test_free_styled_text(tx_styled_text_t *message);
enum { FAKE_ASSET_CAPACITY = 512 };
static int styled_text_allocation_attempts;
static int styled_text_free_count;
static int fail_styled_text_at = -1;
static bool styled_options_valid = true;
static bool saw_input_message;
static tx_styled_text_t fake_styled_text[FAKE_ASSET_CAPACITY];
static char fake_styled_text_text[FAKE_ASSET_CAPACITY][256];
static bool fake_styled_text_alive[FAKE_ASSET_CAPACITY];
static SDL_Rect fake_styled_content[FAKE_ASSET_CAPACITY];
static int fake_styled_height[FAKE_ASSET_CAPACITY];
static texture_t fake_textures[FAKE_ASSET_CAPACITY];
static char fake_texture_text[FAKE_ASSET_CAPACITY][256];
static bool fake_texture_alive[FAKE_ASSET_CAPACITY];
static iface_btn_t fake_buttons[FAKE_ASSET_CAPACITY];
static bool fake_button_alive[FAKE_ASSET_CAPACITY];
static int texture_allocation_attempts;
static int button_allocation_attempts;
static int fail_texture_at = -1;
static int fail_button_at = -1;
static int sound_play_count;

static texture_t *test_create_text(const char *text, SDL_Color color);
static void test_free_texture(texture_t *texture);
static iface_btn_t *test_create_button(SDL_Rect rect, texture_t *label,
										  bool enabled);
static void test_destroy_button(iface_btn_t *button);
static int test_play_sound(int channel, Mix_Chunk *sound, int loops);

static void record_draw(enum draw_event event)
{
	assert(event_count < sizeof(events) / sizeof(events[0]));
	events[event_count++] = event;
}

static void record_animated_draw(enum draw_event event, float limit)
{
	assert(limit == dw_get_animation_limit());
	record_draw(event);
}

#define ha_begin_frame() record_draw(DRAW_FRAME)
#define iw_draw_ins_box() record_draw(DRAW_INSTRUCTIONS)
#define cw_draw_code_window() record_draw(DRAW_CODE)
#define cw_get_challenge_highlight_limit() ((float)dw_get_animation_limit())
#define cw_get_code_list_size() 0
#define sb_draw_stage_btns(size, limit) record_draw(DRAW_CONTROLS)
#define im_draw_imm(limit) record_draw(DRAW_IMMEDIATES)
#define ar_display_arrow(arrow, limit) record_draw(DRAW_EXECUTION_ARROW)
#define bf_draw_buffers(limit) record_draw(DRAW_BUFFERS)
#define rg_draw_registers(limit) record_animated_draw(DRAW_REGISTERS, limit)
#define mc_draw_avatar() record_draw(DRAW_AVATAR)
#define sb_draw_ret_btn() record_draw(DRAW_RETURN)
#define sb_draw_rst_btn() record_draw(DRAW_RESET)
#define sb_draw_hover_labels() record_draw(DRAW_HOVER_LABELS)
#define lv_level_drawings(level) draw_level(level)
#define em_get_escape_state() escape_active
#include "../source/stages.c"
#undef lv_level_drawings

#define set_code_editable level_test_set_code_editable
#define sb_chk_rst_esc_menu_active() escape_active
#define rg_draw_flag_boxes(limit) record_animated_draw(DRAW_FLAG_BOXES, limit)
#define tr_render_current() record_draw(DRAW_TUTORIAL)
#include "../source/levels_lv.c"
#undef set_code_editable

static texture_t *drawn_result_header;
static bool drew_result_status;
#define dw_draw_iface_box_with_status(box, header, success) \
	(drawn_result_header = (header), drew_result_status = true, \
	 record_draw(DRAW_RESULT_BOX))
#define dw_draw_iface_box(box, header) \
	(drawn_result_header = (header), drew_result_status = false, \
	 record_draw(DRAW_RESULT_BOX))
#define tx_draw_styled_text(rect, height, message, offset) record_draw(DRAW_RESULT_MESSAGE)
#define tx_create_styled_text test_create_styled_text
#define tx_free_styled_text test_free_styled_text
#define dw_create_text_tex test_create_text
#define dw_free_texture test_free_texture
#define bt_create_iface_btn test_create_button
#define bt_destroy_iface_btn test_destroy_button
#define Mix_PlayChannel test_play_sound
#define bt_draw_iface_btn(button, blocked, sound) draw_result_button(button)
#include "../source/ui/run_result_rr.c"
#undef tx_create_styled_text
#undef tx_free_styled_text
#undef dw_create_text_tex
#undef dw_free_texture
#undef bt_create_iface_btn
#undef bt_destroy_iface_btn
#undef Mix_PlayChannel

static void draw_level(int level)
{
	record_draw(DRAW_LEVEL_UI);
	lv_level_drawings(level);
}

static int draw_result_button(iface_btn_t *button)
{
	assert(button == g_result_assets.back_button ||
	       button == g_result_assets.continue_button ||
	       button == g_result_assets.inspect_button);
	record_draw(button == g_result_assets.back_button ? DRAW_RESULT_BACK :
	            button == g_result_assets.inspect_button ?
	            DRAW_RESULT_INSPECT : DRAW_RESULT_CONTINUE);
	return BTN_NONE;
}

static tx_styled_text_t *test_create_styled_text(
	SDL_Rect content, int text_height, const char *message,
	const tx_styled_text_options_t *options,
	tx_text_layout_info_t *layout_info)
{
	(void)layout_info;
	int attempt = styled_text_allocation_attempts++;
	if (options == NULL || !options->highlight_arch_tokens ||
	    options->parse_authoring_prefixes ||
	    options->body_color.r != C_WHITE.r ||
	    options->body_color.g != C_WHITE.g ||
	    options->body_color.b != C_WHITE.b) {
		styled_options_valid = false;
	}
	if (strcmp(message,
	           "Cannot read a value from the Input Buffer [ib] because it is empty") == 0) {
		saw_input_message = true;
	}
	if (attempt == fail_styled_text_at) {
		return NULL;
	}
	assert(attempt < FAKE_ASSET_CAPACITY);
	assert(strlen(message) < sizeof(fake_styled_text_text[attempt]));
	strcpy(fake_styled_text_text[attempt], message);
	fake_styled_text_alive[attempt] = true;
	fake_styled_content[attempt] = content;
	fake_styled_height[attempt] = text_height;
	return &fake_styled_text[attempt];
}

static texture_t *test_create_text(const char *text, SDL_Color color)
{
	(void)color;
	int attempt = texture_allocation_attempts++;
	if (attempt == fail_texture_at) {
		return NULL;
	}
	assert(attempt < FAKE_ASSET_CAPACITY);
	assert(strlen(text) < sizeof(fake_texture_text[attempt]));
	strcpy(fake_texture_text[attempt], text);
	fake_textures[attempt].w = (int)strlen(text) * 8;
	fake_textures[attempt].h = 16;
	fake_texture_alive[attempt] = true;
	return &fake_textures[attempt];
}

static void test_free_texture(texture_t *texture)
{
	if (texture == NULL) {
		return;
	}
	for (int index = 0; index < texture_allocation_attempts; index++) {
		if (&fake_textures[index] == texture) {
			assert(fake_texture_alive[index]);
			fake_texture_alive[index] = false;
			return;
		}
	}
	assert(false && "unexpected texture ownership");
}

static iface_btn_t *test_create_button(SDL_Rect rect, texture_t *label,
										 bool enabled)
{
	int attempt = button_allocation_attempts++;
	if (attempt == fail_button_at) {
		return NULL;
	}
	assert(attempt < FAKE_ASSET_CAPACITY);
	iface_btn_t *button = &fake_buttons[attempt];
	button->r = rect;
	button->t = label;
	button->enabled = enabled;
	button->hovered = false;
	fake_button_alive[attempt] = true;
	return button;
}

static void test_destroy_button(iface_btn_t *button)
{
	assert(button != NULL);
	for (int index = 0; index < button_allocation_attempts; index++) {
		if (&fake_buttons[index] == button) {
			assert(fake_button_alive[index]);
			fake_button_alive[index] = false;
			test_free_texture(button->t);
			return;
		}
	}
	assert(false && "unexpected button ownership");
}

static int test_play_sound(int channel, Mix_Chunk *sound, int loops)
{
	assert(channel == -1);
	assert(sound != NULL);
	assert(loops == 0);
	sound_play_count++;
	return 0;
}

static void test_free_styled_text(tx_styled_text_t *message)
{
	if (message == NULL) {
		return;
	}
	for (int index = 0; index < styled_text_allocation_attempts; index++) {
		if (&fake_styled_text[index] == message) {
			assert(fake_styled_text_alive[index]);
			fake_styled_text_alive[index] = false;
			styled_text_free_count++;
			return;
		}
	}
	assert(false && "unexpected styled-text ownership");
}

typedef struct expected_operation_t {
	int operation_id;
	l10n_key_t message_key;
	bool success;
	const char *english;
	const char *spanish;
} expected_operation_t;

static const expected_operation_t expected_operations[] = {
	{INPUT_BUFFER_EMPTY, L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY, false,
	 "Cannot read a value from the Input Buffer [ib] because it is empty",
	 "No se puede leer un valor del Input Buffer [ib] porque está vacío"},
	{REG_VALUE_INVALID, L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED, false,
	 "Register cannot be read before a value is stored",
	 "No se puede leer un Register antes de almacenar un valor"},
	{FLAG_VALUE_INVALID, L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED, false,
	 "FLAG cannot be read before a comparison sets it",
	 "No se puede leer FLAG antes de que una comparación lo establezca"},
	{INVALID_OUTPUT_VALUE, L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT, false,
	 "Output Buffer [ob] does not match the expected output",
	 "El Output Buffer [ob] no coincide con la salida esperada"},
	{UNPROCESSED_IB_VALUES,
	 L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED, false,
	 "Output is correct, but not all input values were processed",
	 "La salida es correcta, pero no se procesaron todos los valores de entrada"},
	{EXCEEDS_CODE_LIMIT, L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED, false,
	 "Correct output but exceeds code size limit",
	 "La salida es correcta, pero se excedió el límite de tamaño del código"},
	{OUTPUT_BUFFER_INCOMPLETE,
	 L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE, false,
	 "The Output Buffer [ob] contains fewer items than expected after execution",
	 "El Output Buffer [ob] contiene menos elementos de los esperados después de la ejecución"},
	{MC_WIN, L10N_KEY_RESULT_MESSAGE_SUCCESS, true,
	 "Execution produced the expected output",
	 "La ejecución produjo la salida esperada"},
	{VALIDATION_FAILED, L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED, false,
	 "Output is correct for this input, but execution fails with another input sequence",
	 "La salida es correcta para esta entrada, pero la ejecución falla con otra secuencia de entrada"},
	{VALIDATION_UNAVAILABLE,
	 L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE, false,
	 "Additional input validation unavailable; level not completed",
	 "Validación con entradas adicionales no disponible; nivel no completado"}
};

_Static_assert(sizeof(expected_operations) / sizeof(expected_operations[0]) ==
	OPERATION_MAX - 1, "every result operation must have localization coverage");

static const char *fake_styled_text_contents(const tx_styled_text_t *message)
{
	for (int index = 0; index < styled_text_allocation_attempts; index++) {
		if (&fake_styled_text[index] == message &&
		    fake_styled_text_alive[index]) {
			return fake_styled_text_text[index];
		}
	}
	assert(false && "styled text is not currently owned");
	return "";
}

static const char *fake_texture_contents(const texture_t *texture)
{
	for (int index = 0; index < texture_allocation_attempts; index++) {
		if (&fake_textures[index] == texture && fake_texture_alive[index]) {
			return fake_texture_text[index];
		}
	}
	assert(false && "texture is not currently owned");
	return "";
}

static int count_live_styled_text(void)
{
	int count = 0;
	for (int index = 0; index < FAKE_ASSET_CAPACITY; index++) {
		if (fake_styled_text_alive[index]) count++;
	}
	return count;
}

static int count_live_textures(void)
{
	int count = 0;
	for (int index = 0; index < FAKE_ASSET_CAPACITY; index++) {
		if (fake_texture_alive[index]) count++;
	}
	return count;
}

static int count_live_buttons(void)
{
	int count = 0;
	for (int index = 0; index < FAKE_ASSET_CAPACITY; index++) {
		if (fake_button_alive[index]) count++;
	}
	return count;
}

/* One styled message per result operation. */
enum { RESULT_MESSAGE_COUNT = OPERATION_MAX - INPUT_BUFFER_EMPTY };
/* Three headings plus the Back, Continue and Inspect button labels. */
enum { RESULT_TEXTURE_COUNT = 6 };
enum { RESULT_BUTTON_COUNT = 3 };

static void assert_live_asset_counts(int styled, int textures, int buttons)
{
	assert(count_live_styled_text() == styled);
	assert(count_live_textures() == textures);
	assert(count_live_buttons() == buttons);
}

static int count_token(const char *text, const char *token)
{
	int count = 0;
	const char *cursor = text;
	while ((cursor = strstr(cursor, token)) != NULL) {
		count++;
		cursor += strlen(token);
	}
	return count;
}

static void assert_localized_assets(l10n_language_t language)
{
	const char *completed = language == L10N_ENGLISH ?
		"RUN COMPLETED" : "EJECUCIÓN COMPLETADA";
	const char *failed = language == L10N_ENGLISH ?
		"RUN FAILED" : "EJECUCIÓN FALLIDA";
	const char *inconclusive = language == L10N_ENGLISH ?
		"VALIDATION INCOMPLETE" : "VALIDACIÓN INCOMPLETA";
	const char *back = language == L10N_ENGLISH ? "BACK" : "ATRÁS";
	const char *continue_text =
		language == L10N_ENGLISH ? "CONTINUE" : "CONTINUAR";
	const char *inspect =
		language == L10N_ENGLISH ? "INSPECT" : "INSPECCIONAR";
	assert(strcmp(fake_texture_contents(g_result_assets.completed_heading),
	              completed) == 0);
	assert(strcmp(fake_texture_contents(g_result_assets.failed_heading),
	              failed) == 0);
	assert(strcmp(fake_texture_contents(g_result_assets.inconclusive_heading),
	              inconclusive) == 0);
	assert(strcmp(fake_texture_contents(g_result_assets.back_button->t),
	              back) == 0);
	assert(strcmp(fake_texture_contents(g_result_assets.continue_button->t),
	              continue_text) == 0);
	assert(strcmp(fake_texture_contents(g_result_assets.inspect_button->t),
	              inspect) == 0);

	for (size_t index = 0;
	     index < sizeof(expected_operations) / sizeof(expected_operations[0]);
	     index++) {
		const expected_operation_t *expected = &expected_operations[index];
		const rr_operation_mapping_t *mapping =
			rr_get_operation_mapping(expected->operation_id);
		assert(mapping != NULL);
		assert(mapping->message_key == expected->message_key);
		assert(mapping->success == expected->success);
		assert(rr_is_valid_operation(expected->operation_id));
		assert(rr_is_success(expected->operation_id) == expected->success);
		assert(rr_is_failure(expected->operation_id) == !expected->success);

		l10n_result_t localized =
			l10n_lookup_key_for_language(language, expected->message_key);
		assert(localized.status == L10N_OK);
		assert(strcmp(localized.text,
		              language == L10N_ENGLISH ?
		              expected->english : expected->spanish) == 0);
		assert(strcmp(fake_styled_text_contents(
		                  rr_get_message(expected->operation_id)),
		              localized.text) == 0);

		run_result_layout_t layout;
		assert(rr_get_layout(expected->success ||
		                     expected->operation_id == VALIDATION_FAILED,
		                     &layout));
		int asset_index = -1;
		tx_styled_text_t *message =
			g_result_assets.messages[expected->operation_id];
		for (int candidate = 0;
		     candidate < styled_text_allocation_attempts; candidate++) {
			if (&fake_styled_text[candidate] == message) {
				asset_index = candidate;
				break;
			}
		}
		assert(asset_index >= 0);
		assert(fake_styled_content[asset_index].x == layout.message.x);
		assert(fake_styled_content[asset_index].y == layout.message.y);
		assert(fake_styled_content[asset_index].w == layout.message.w);
		assert(fake_styled_content[asset_index].h == layout.message.h);
		assert(fake_styled_height[asset_index] == layout.text_height);
	}

	assert(!rr_is_valid_operation(NO_OPERATION));
	assert(!rr_is_valid_operation(-1));
	assert(!rr_is_valid_operation(OPERATION_MAX));
	assert(!rr_is_valid_operation(INT_MIN));
	assert(rr_get_operation_mapping(NO_OPERATION) == NULL);
	assert(rr_get_operation_mapping(OPERATION_MAX) == NULL);

	static const struct {
		l10n_key_t key;
		const char *token;
	} protected_tokens[] = {
		{L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY, "Input Buffer [ib]"},
		{L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED, "Register"},
		{L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED, "FLAG"},
		{L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT, "Output Buffer [ob]"},
		{L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE, "Output Buffer [ob]"}
	};
	for (size_t index = 0;
	     index < sizeof(protected_tokens) / sizeof(protected_tokens[0]);
	     index++) {
		for (int text_language = L10N_ENGLISH;
		     text_language <= L10N_SPANISH; text_language++) {
			l10n_result_t text = l10n_lookup_key_for_language(
				(l10n_language_t)text_language,
				protected_tokens[index].key);
			assert(text.status == L10N_OK);
			assert(count_token(text.text, protected_tokens[index].token) == 1);
		}
	}
}

typedef enum failure_stage_t {
	FAIL_STYLED_TEXT,
	FAIL_TEXTURE,
	FAIL_BUTTON
} failure_stage_t;

static void assert_same_assets(const rr_assets_t *first,
	                           const rr_assets_t *second)
{
	for (int operation_id = INPUT_BUFFER_EMPTY;
	     operation_id < OPERATION_MAX; operation_id++) {
		assert(first->messages[operation_id] ==
		       second->messages[operation_id]);
	}
	assert(first->completed_heading == second->completed_heading);
	assert(first->failed_heading == second->failed_heading);
	assert(first->inconclusive_heading == second->inconclusive_heading);
	assert(first->back_button == second->back_button);
	assert(first->continue_button == second->continue_button);
	assert(first->inspect_button == second->inspect_button);
}

static void test_transactional_refresh_failure(failure_stage_t stage,
	                                           int failure_offset)
{
	assert(l10n_current_language() == L10N_ENGLISH);
	rr_assets_t previous = g_result_assets;
	int previous_operation = MC_WIN;
	g_presented_operation_id = previous_operation;
	g_result_sound_played = true;
	g_result_assets.back_button->enabled = false;
	g_result_assets.back_button->hovered = true;
	g_result_assets.continue_button->enabled = true;
	g_result_assets.continue_button->hovered = true;
	uint64_t previous_revision = g_asset_revision;

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	uint64_t failed_revision = l10n_revision();
	assert(failed_revision != previous_revision);
	switch (stage) {
	case FAIL_STYLED_TEXT:
		fail_styled_text_at = styled_text_allocation_attempts + failure_offset;
		break;
	case FAIL_TEXTURE:
		fail_texture_at = texture_allocation_attempts + failure_offset;
		break;
	case FAIL_BUTTON:
		fail_button_at = button_allocation_attempts + failure_offset;
		break;
	}

	int styled_before = styled_text_allocation_attempts;
	int textures_before = texture_allocation_attempts;
	int buttons_before = button_allocation_attempts;
	assert(!rr_refresh_if_stale());
	fail_styled_text_at = -1;
	fail_texture_at = -1;
	fail_button_at = -1;
	assert_same_assets(&previous, &g_result_assets);
	assert(g_asset_revision == previous_revision);
	assert(g_failed_revision == failed_revision);
	assert(g_presented_operation_id == previous_operation);
	assert(g_result_sound_played);
	assert(!g_result_assets.back_button->enabled);
	assert(g_result_assets.back_button->hovered);
	assert(g_result_assets.continue_button->enabled);
	assert(g_result_assets.continue_button->hovered);
	assert_localized_assets(L10N_ENGLISH);
	assert_live_asset_counts(RESULT_MESSAGE_COUNT, RESULT_TEXTURE_COUNT, RESULT_BUTTON_COUNT);

	int styled_after_failure = styled_text_allocation_attempts;
	int textures_after_failure = texture_allocation_attempts;
	int buttons_after_failure = button_allocation_attempts;
	assert(!rr_refresh_if_stale());
	assert(styled_text_allocation_attempts == styled_after_failure);
	assert(texture_allocation_attempts == textures_after_failure);
	assert(button_allocation_attempts == buttons_after_failure);
	assert(styled_text_allocation_attempts > styled_before ||
	       texture_allocation_attempts > textures_before ||
	       button_allocation_attempts > buttons_before);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(rr_refresh_if_stale());
	assert(g_asset_revision == l10n_revision());
	assert(g_failed_revision == 0);
	assert(g_presented_operation_id == previous_operation);
	assert(g_result_sound_played);
	assert(!g_result_assets.back_button->enabled);
	assert(g_result_assets.back_button->hovered);
	assert(g_result_assets.continue_button->enabled);
	assert(g_result_assets.continue_button->hovered);
	assert_localized_assets(L10N_ENGLISH);
	assert_live_asset_counts(RESULT_MESSAGE_COUNT, RESULT_TEXTURE_COUNT, RESULT_BUTTON_COUNT);
}

static void test_transactional_refresh(void)
{
	assert(l10n_current_language() == L10N_ENGLISH);
	uint64_t revision = l10n_revision();
	int styled_before = styled_text_allocation_attempts;
	int textures_before = texture_allocation_attempts;
	int buttons_before = button_allocation_attempts;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == revision);
	assert(rr_refresh_if_stale());
	assert(styled_text_allocation_attempts == styled_before);
	assert(texture_allocation_attempts == textures_before);
	assert(button_allocation_attempts == buttons_before);

	for (int failure = 0; failure < RESULT_MESSAGE_COUNT; failure++) {
		test_transactional_refresh_failure(FAIL_STYLED_TEXT, failure);
	}
	for (int failure = 0; failure < RESULT_TEXTURE_COUNT; failure++) {
		test_transactional_refresh_failure(FAIL_TEXTURE, failure);
	}
	for (int failure = 0; failure < RESULT_BUTTON_COUNT; failure++) {
		test_transactional_refresh_failure(FAIL_BUTTON, failure);
	}

	ms_reset_mouse_values();
	int sounds_before = sound_play_count;
	assert(rr_update(MC_WIN) == RUN_RESULT_ACTION_NONE);
	assert(sound_play_count == sounds_before);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	fail_styled_text_at = styled_text_allocation_attempts;
	assert(!rr_refresh_if_stale());
	fail_styled_text_at = -1;
	int attempts_after_failure = styled_text_allocation_attempts;
	assert(!rr_refresh_if_stale());
	assert(styled_text_allocation_attempts == attempts_after_failure);
	assert(g_failed_revision == l10n_revision());
	assert(rr_update(OUTPUT_BUFFER_INCOMPLETE) == RUN_RESULT_ACTION_NONE);
	assert(g_presented_operation_id == OUTPUT_BUFFER_INCOMPLETE);
	assert(g_asset_revision == l10n_revision());
	assert(g_failed_revision == 0);
	assert(g_result_sound_played);
	assert(sound_play_count == sounds_before + 1);
	assert_localized_assets(L10N_SPANISH);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(rr_refresh_if_stale());
	assert_localized_assets(L10N_ENGLISH);
}

static void test_render_order(int level, int operation, bool flags_visible)
{
	lp_configure(false, false, false, flags_visible, true, true);
	event_count = 0;
	stage_drawings(level, operation);
	size_t cursor = 0;
	for (enum draw_event event = DRAW_FRAME; event <= DRAW_LEVEL_UI; event++) {
		assert(events[cursor++] == event);
	}
	if (flags_visible) {
		assert(events[cursor++] == DRAW_FLAG_BOXES);
	}
	assert(events[cursor++] == DRAW_TUTORIAL);
	if (operation != NO_OPERATION) {
		assert(rr_is_valid_operation(operation));
		assert(events[cursor++] == DRAW_RESULT_BOX);
		assert(events[cursor++] == DRAW_RESULT_MESSAGE);
		assert(events[cursor++] == DRAW_RESULT_BACK);
		if (operation == MC_WIN) {
			assert(events[cursor++] == DRAW_RESULT_CONTINUE);
		}
	}
	assert(events[cursor++] == DRAW_HOVER_LABELS);
	assert(cursor == event_count);
}

static void release_at(SDL_Rect rect)
{
	ms_reset_mouse_values();
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONUP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.x = rect.x + rect.w / 2;
	event.button.y = rect.y + rect.h / 2;
	ms_mouse_button_handler(event);
}

static void test_result_buttons(void)
{
	const int operations[] = {OUTPUT_BUFFER_INCOMPLETE, MC_WIN};
	int sounds_before = sound_play_count;
	for (size_t index = 0; index < sizeof(operations) / sizeof(operations[0]); index++) {
		int operation = operations[index];
		run_result_layout_t layout;
		assert(rr_get_layout(operation == MC_WIN, &layout));
		release_at(layout.back_button);
		assert(rr_update(operation) == RUN_RESULT_ACTION_BACK);
		assert(sound_play_count == sounds_before + (int)index + 1);
		assert(!ms_left_released());
		if (operation == MC_WIN) {
			release_at(layout.continue_button);
			assert(rr_update(operation) == RUN_RESULT_ACTION_CONTINUE);
			assert(sound_play_count == sounds_before + 2);
			assert(!ms_left_released());
		}
		escape_active = true;
		release_at(layout.back_button);
		assert(rr_update(operation) == RUN_RESULT_ACTION_NONE);
		event_count = 0;
		rr_render(operation);
		assert(event_count == 0);
		escape_active = false;
	}

	run_result_layout_t layout;
	assert(rr_get_layout(true, &layout));
	release_at(layout.continue_button);
	assert(rr_update(VALIDATION_FAILED) == RUN_RESULT_ACTION_INSPECT);
	release_at(layout.continue_button);
	assert(rr_update(OUTPUT_BUFFER_INCOMPLETE) == RUN_RESULT_ACTION_NONE);
	release_at(layout.back_button);
	assert(rr_update(VALIDATION_FAILED) == RUN_RESULT_ACTION_BACK);
	event_count = 0;
	rr_render(VALIDATION_FAILED);
	assert(event_count == 4);
	assert(events[2] == DRAW_RESULT_BACK);
	assert(events[3] == DRAW_RESULT_INSPECT);

	assert(!rr_is_valid_operation(NO_OPERATION));
	assert(!rr_is_valid_operation(-1));
	assert(!rr_is_valid_operation(OPERATION_MAX));
}

static void test_partial_initialization_cleanup(void)
{
	rr_destroy();
	assert(!g_initialized);
	assert(g_result_assets.back_button == NULL);
	assert(g_result_assets.continue_button == NULL);
	int styled_attempts_before = styled_text_allocation_attempts;
	fail_styled_text_at = styled_text_allocation_attempts + 3;
	styled_text_free_count = 0;
	styled_options_valid = true;
	saw_input_message = false;

	assert(!rr_initialize());
	assert(styled_text_allocation_attempts == styled_attempts_before + 4);
	assert(styled_text_free_count == 3);
	assert(styled_options_valid);
	assert(saw_input_message);
	assert(g_result_assets.messages[INPUT_BUFFER_EMPTY] == NULL);
	assert(g_result_assets.messages[MC_WIN] == NULL);
	assert(!g_initialized && !g_layout_resolved);
	run_result_layout_t layout;
	assert(!rr_get_layout(false, &layout));

	rr_destroy();
	assert(styled_text_free_count == 3);

	fail_styled_text_at = -1;
	assert(rr_initialize());
	assert(g_initialized);
	assert(g_result_assets.messages[MC_WIN] != NULL);
	assert(g_result_assets.messages[OUTPUT_BUFFER_INCOMPLETE] != NULL);
	assert(g_result_assets.messages[INPUT_BUFFER_EMPTY] != NULL);
}

static void test_validation_result_headings(void)
{
	rr_render(VALIDATION_FAILED);
	assert(drawn_result_header == g_result_assets.failed_heading);
	assert(drew_result_status);

	drawn_result_header = NULL;
	rr_render(VALIDATION_UNAVAILABLE);
	assert(drawn_result_header == g_result_assets.inconclusive_heading);
	assert(drawn_result_header != g_result_assets.failed_heading);
	assert(!drew_result_status);
	assert(!rr_is_success(VALIDATION_UNAVAILABLE));
}

static void test_open_and_closed_modal_refresh(void)
{
	ms_reset_mouse_values();
	g_presented_operation_id = MC_WIN;
	g_result_sound_played = true;
	int sounds_before = sound_play_count;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	event_count = 0;
	rr_render(MC_WIN);
	assert(g_asset_revision == l10n_revision());
	assert_localized_assets(L10N_SPANISH);
	assert(g_presented_operation_id == MC_WIN);
	assert(g_result_sound_played);
	assert(sound_play_count == sounds_before);
	assert(event_count == 4);
	assert(events[0] == DRAW_RESULT_BOX);
	assert(events[1] == DRAW_RESULT_MESSAGE);
	assert(events[2] == DRAW_RESULT_BACK);
	assert(events[3] == DRAW_RESULT_CONTINUE);
	assert(rr_update(MC_WIN) == RUN_RESULT_ACTION_NONE);
	assert(sound_play_count == sounds_before);

	escape_active = true;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	event_count = 0;
	rr_render(MC_WIN);
	assert(g_asset_revision == l10n_revision());
	assert_localized_assets(L10N_ENGLISH);
	assert(g_presented_operation_id == MC_WIN);
	assert(g_result_sound_played);
	assert(sound_play_count == sounds_before);
	assert(event_count == 0);
	assert(rr_update(MC_WIN) == RUN_RESULT_ACTION_NONE);
	escape_active = false;

	assert(rr_update(NO_OPERATION) == RUN_RESULT_ACTION_NONE);
	assert(!g_result_sound_played);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(rr_update(MC_WIN) == RUN_RESULT_ACTION_NONE);
	assert_localized_assets(L10N_SPANISH);
	assert(sound_play_count == sounds_before + 1);
	assert(g_presented_operation_id == MC_WIN);
	assert(g_result_sound_played);
}

int main(void)
{
	static Mix_Chunk result_sound;
	assert(!rr_initialize());
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	g_sfx_run_win = &result_sound;
	g_sfx_run_error = &result_sound;
	assert(rr_initialize());
	assert(g_asset_revision == l10n_revision());
	assert_localized_assets(L10N_ENGLISH);
	const int levels[] = {LV_LEVEL_13, LV_LEVEL_0};
	const int operations[] = {
		NO_OPERATION, INPUT_BUFFER_EMPTY, REG_VALUE_INVALID, FLAG_VALUE_INVALID,
		INVALID_OUTPUT_VALUE, UNPROCESSED_IB_VALUES, EXCEEDS_CODE_LIMIT,
		OUTPUT_BUFFER_INCOMPLETE, MC_WIN
	};
	for (size_t level_index = 0; level_index < sizeof(levels) / sizeof(levels[0]); level_index++) {
		for (size_t operation_index = 0; operation_index < sizeof(operations) / sizeof(operations[0]); operation_index++) {
			test_render_order(levels[level_index], operations[operation_index], true);
			test_render_order(levels[level_index], operations[operation_index], false);
		}
	}
	test_result_buttons();
	test_partial_initialization_cleanup();
	assert_localized_assets(L10N_ENGLISH);
	test_transactional_refresh();
	test_open_and_closed_modal_refresh();
	test_validation_result_headings();
	rr_destroy();
	assert_live_asset_counts(0, 0, 0);
	rr_destroy();
	l10n_shutdown();
	puts("Run-result render order and button tests passed");
	return 0;
}
