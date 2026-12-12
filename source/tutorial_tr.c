#include <assert.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "arrow_ar.h"
#include "aux.h"
#include "buffers_bf.h"
#include "code_line_cl.h"
#include "code_window_cw.h"
#include "gameplay/interaction_rules_ir.h"
#include "immediates_im.h"
#include "instruction_window_iw.h"
#include "mouse_ms.h"
#include "registers_rg.h"
#include "stage_buttons_sb.h"
#include "text_tx.h"
#include "tutorial_tr.h"
#include "tutorial_tr_internal.h"
#include "game_mechanics_mc.h"
#include "utf8_u8.h"

#define TUTORIAL_PATH_FORMAT "data/levels/%02d/tutorial.cfg"
#define TUTORIAL_MAX_STEPS 32

static tutorial_step_t        g_steps[TUTORIAL_MAX_STEPS];
static int                    g_step_count;
static const tutorial_step_t *g_current_step = NULL;
static bool                   g_tutorials_enabled = true;
static bool                   g_review_suspended;

static tutorial_step_t *find_step(const char *name);
static bool tr_step_matches(const tutorial_step_t *step,
                            const cs_context_t *context,
                            bool ignore_execution_state);
static bool tr_refresh_step_text(tutorial_step_t *step);
static int get_header(tutorial_header_t header);
static void tr_reset_presentation(void);

_Static_assert((int)TUTORIAL_HEADER_NONE == (int)TX_NONE,
               "tutorial and shared no-header IDs must match");
_Static_assert((int)TUTORIAL_HEADER_SYSTEM_MESSAGE == (int)TX_SYSMES,
               "tutorial and shared system-message IDs must match");
_Static_assert((int)TUTORIAL_HEADER_SYSTEM_NOTICE == (int)TX_SYSNOT,
               "tutorial and shared system-notice IDs must match");
_Static_assert((int)TUTORIAL_HEADER_SYSTEM_WARNING == (int)TX_SYSWAR,
               "tutorial and shared system-warning IDs must match");
_Static_assert((int)TUTORIAL_HEADER_INSTRUCTION == (int)TX_INS,
               "tutorial and shared instruction IDs must match");

enum { TR_LANGUAGE_COUNT = (int)L10N_SPANISH + 1 };
_Static_assert(TR_LANGUAGE_COUNT ==
               sizeof(((tutorial_step_t *)0)->localized_text) /
               sizeof(((tutorial_step_t *)0)->localized_text[0]),
               "tutorial localized text must cover every l10n language");

#ifdef TR_TUTORIAL_TESTING
static tr_text_factory_t g_test_text_factory;
static tr_hint_factory_t g_test_hint_factory;
static unsigned int g_test_parse_count;
static tr_presentation_free_counts_t g_test_presentation_free_counts;

unsigned int tr_get_parse_count_for_testing(void) { return g_test_parse_count; }

void tr_reset_presentation_free_counts_for_testing(void)
{
	g_test_presentation_free_counts = (tr_presentation_free_counts_t){0};
}

tr_presentation_free_counts_t tr_get_presentation_free_counts_for_testing(void)
{
	return g_test_presentation_free_counts;
}

void tr_set_text_factories_for_testing(
	tr_text_factory_t text_factory, tr_hint_factory_t hint_factory)
{
	g_test_text_factory = text_factory;
	g_test_hint_factory = hint_factory;
}

#endif

static void tr_free_presentation_assets(tx_styled_text_t *message,
                                       texture_t *header,
                                       texture_array_t *hint)
{
#ifdef TR_TUTORIAL_TESTING
	if (message != NULL) g_test_presentation_free_counts.messages++;
	if (header != NULL) g_test_presentation_free_counts.headers++;
	if (hint != NULL) g_test_presentation_free_counts.hints++;
#endif
	tx_free_styled_text(message);
	dw_free_texture(header);
	dw_free_texture_array(hint);
}

static void tr_destroy_steps(tutorial_step_t *steps, int count)
{
	if (steps == NULL || count < 0 || count > TUTORIAL_MAX_STEPS) return;
	for (int index = 0; index < count; index++) {
		tr_free_presentation_assets(steps[index].text_message,
		                            steps[index].text_header,
		                            steps[index].text_dismiss_hint);
		free(steps[index].localized_text[0]);
		free(steps[index].localized_text[1]);
	}
}

static int tr_get_edit_exception(const tutorial_step_t *step,
                                 const cs_context_t    *context)
{
	if (step == NULL || context == NULL) {
		return IR_NO_EXCEPTION;
	}

	switch (step->effect_code_editable_exception) {
	case TUTORIAL_EDIT_EXCEPTION_INSTRUCTION:
		return IR_INSTRUCTION_EXCEPTION;

	case TUTORIAL_EDIT_EXCEPTION_LAST_LINE:
		return context->code_size;

	case TUTORIAL_EDIT_EXCEPTION_LAST_OPERAND_2:
		return IR_OPERAND_2_LAST;

	case TUTORIAL_EDIT_EXCEPTION_NONE:
	case TUTORIAL_EDIT_EXCEPTION_UNSET:
	default:
		return IR_NO_EXCEPTION;
	}
}

static void tr_apply_step_effects(const tutorial_step_t *step,
                                  const cs_context_t    *context)
{
	if (step == NULL) {
		return;
	}

	if (step->effect_code_editable >= 0) {
		int exception = tr_get_edit_exception(step, context);

		ir_set_code_editable(step->effect_code_editable != 0, exception);
	}

	if (step->effect_buffer_selectable >= 0) {
		ir_set_buffer_selectable(step->effect_buffer_selectable != 0);
	}

	if (step->effect_register_selectable >= 0) {
		ir_set_register_selectable(step->effect_register_selectable != 0);
	}

	if (step->effect_arrange_enabled >= 0) {
		ir_set_arrange_enabled(step->effect_arrange_enabled != 0);
	}

	if (step->effect_delete_enabled >= 0) {
		ir_set_delete_enabled(step->effect_delete_enabled != 0);
	}
}

static void tr_initialize_step_arrows(const tutorial_step_t *step)
{
	if (step == NULL) {
		return;
	}

	for (int index = 0; index < step->arrow_count; index++) {
		ar_init_arrow(step->arrow_ids[index]);
	}
}

static void tr_process_state_dismissals(const cs_context_t *context)
{
	if (context == NULL) {
		return;
	}

	bool operation_error = context->operation_flag != NO_OPERATION &&
	                       context->operation_flag != MC_WIN;

	if (!operation_error) {
		return;
	}

	for (int index = 0; index < g_step_count; index++) {
		tutorial_step_t *step = &g_steps[index];

		if (step->dismiss == TUTORIAL_DISMISS_OPERATION_ERROR &&
		    tr_step_matches(step, context, true)) {
			step->active = false;
		}
	}
}

static void tr_reset_presentation(void)
{
	cw_set_challenge_highlight(false);
	cw_set_code_box_highlight(false);
	bf_set_buffer_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false, false);
	rg_set_register_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, STEP, false);
	sb_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, FAST, false);
	rg_set_zero_flag_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, false);
	iw_set_highlight_instructions(0);
}

void tr_set_tutorials_enabled(bool enabled)
{
	g_tutorials_enabled = enabled;
	if (!enabled) {
		tr_reset_presentation();
		g_current_step = NULL;
		ir_restore_base_rules();
	}
}

bool tr_are_tutorials_enabled(void)
{
	return g_tutorials_enabled;
}

void tr_set_review_suspended(bool suspended)
{
	if (g_review_suspended == suspended) return;
	g_review_suspended = suspended;
	if (suspended) {
		tr_reset_presentation();
		ir_restore_base_rules();
	}
}

bool tr_is_review_suspended(void)
{
	return g_review_suspended;
}

/* Updates the first matching tutorial step and applies its interaction effects. */
const tutorial_step_t *tr_update(const cs_context_t *context)
{
	if (g_review_suspended) return g_current_step;
	ir_restore_base_rules();

	if (!g_tutorials_enabled) {
		tr_reset_presentation();
		g_current_step = NULL;
		return NULL;
	}
	if (context == NULL) {
		tr_reset_presentation();
		g_current_step = NULL;
		return NULL;
	}
	tr_process_state_dismissals(context);
	const tutorial_step_t *step = tr_get_matching_step(context);

	if (step == NULL) {
		tr_reset_presentation();
		g_current_step = NULL;
		return NULL;
	}
	cw_set_challenge_highlight(
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_CHALLENGE) != 0);
	cw_set_code_box_highlight(
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_CODE_BOX) != 0);
	bf_set_buffer_highlight_source(
	    UI_HIGHLIGHT_SOURCE_TUTORIAL,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_INPUT_BUFFER) != 0,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER) != 0);
	rg_set_register_highlight_source(
	    UI_HIGHLIGHT_SOURCE_TUTORIAL,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_REGISTERS) != 0);
	rg_set_zero_flag_highlight_source(
		UI_HIGHLIGHT_SOURCE_TUTORIAL,
		(step->highlight_targets & TUTORIAL_HIGHLIGHT_ZERO_FLAG) != 0);
	im_set_highlight_source(
	    UI_HIGHLIGHT_SOURCE_TUTORIAL,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_IMMEDIATES) != 0);
	sb_set_highlight_source(
	    UI_HIGHLIGHT_SOURCE_TUTORIAL, STEP,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_STEP) != 0);
	sb_set_highlight_source(
	    UI_HIGHLIGHT_SOURCE_TUTORIAL, FAST,
	    (step->highlight_targets & TUTORIAL_HIGHLIGHT_FAST) != 0);
	iw_set_highlight_instructions(step->highlight_instruction_mask);

	if (step != g_current_step) {
		g_current_step = step;
		tutorial_step_t *mutable_step = find_step(step->name);
		if (mutable_step != NULL) mutable_step->text_failed_revision = 0;
		tr_initialize_step_arrows(step);
	}

	tr_apply_step_effects(step, context);

	return step;
}

void tr_render_current(void)
{
	if (!g_review_suspended && g_tutorials_enabled &&
	    g_current_step != NULL) {
		tr_render_step(g_current_step->name);
	}
}

static char *trim(char *text)
{
	while (isspace((unsigned char)*text)) {
		text++;
	}

	char *end = text + strlen(text);
	while (end > text && isspace((unsigned char)end[-1])) {
		end--;
	}
	*end = '\0';

	return text;
}

static bool parse_effect_bool(const char *text, int *result)
{
	if (text == NULL || result == NULL) {
		return false;
	}

	if (strcmp(text, "0") == 0) {
		*result = 0;
		return true;
	}

	if (strcmp(text, "1") == 0) {
		*result = 1;
		return true;
	}

	return false;
}

bool tr_parse_highlights(char *text, int *targets)
{
	if (text == NULL || targets == NULL) {
		return false;
	}

	*targets = 0;
	char *token = strtok(text, ",");
	if (token == NULL) {
		return false;
	}

	while (token != NULL) {
		char *highlight = trim(token);
		if (strcmp(highlight, "challenge") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_CHALLENGE;
		} else if (strcmp(highlight, "code_box") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_CODE_BOX;
		} else if (strcmp(highlight, "input_buffer") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_INPUT_BUFFER;
		} else if (strcmp(highlight, "output_buffer") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER;
		} else if (strcmp(highlight, "register") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_REGISTERS;
		} else if (strcmp(highlight, "immediate") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_IMMEDIATES;
		} else if (strcmp(highlight, "step") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_STEP;
		} else if (strcmp(highlight, "fast") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_FAST;
		} else if (strcmp(highlight, "zero_flag") == 0) {
			*targets |= TUTORIAL_HIGHLIGHT_ZERO_FLAG;
		} else {
			return false;
		}
		token = strtok(NULL, ",");
	}

	return *targets != 0;
}

static bool parse_box(const char *text, tutorial_box_t *box)
{
	if (strcmp(text, "center_up") == 0) {
		*box = TUTORIAL_BOX_CENTER_UP;
	} else if (strcmp(text, "upper") == 0) {
		*box = TUTORIAL_BOX_UPPER;
	} else if (strcmp(text, "upper_right") == 0) {
		*box = TUTORIAL_BOX_UPPER_RIGHT;
	} else if (strcmp(text, "center") == 0) {
		*box = TUTORIAL_BOX_CENTER;
	} else if (strcmp(text, "center_right") == 0) {
		*box = TUTORIAL_BOX_CENTER_RIGHT;
	} else if (strcmp(text, "lower") == 0) {
		*box = TUTORIAL_BOX_LOWER;
	} else if (strcmp(text, "code") == 0) {
		*box = TUTORIAL_BOX_CODE;
	} else if (strcmp(text, "instruction") == 0) {
		*box = TUTORIAL_BOX_INSTRUCTION;
	} else {
		return false;
	}

	return true;
}

static bool parse_header(const char *text, tutorial_header_t *header)
{
	if (strcmp(text, "none") == 0) {
		*header = TUTORIAL_HEADER_NONE;
	} else if (strcmp(text, "system_message") == 0) {
		*header = TUTORIAL_HEADER_SYSTEM_MESSAGE;
	} else if (strcmp(text, "system_notice") == 0) {
		*header = TUTORIAL_HEADER_SYSTEM_NOTICE;
	} else if (strcmp(text, "system_warning") == 0) {
		*header = TUTORIAL_HEADER_SYSTEM_WARNING;
	} else if (strcmp(text, "instruction") == 0) {
		*header = TUTORIAL_HEADER_INSTRUCTION;
	} else {
		return false;
	}

	return true;
}

static bool parse_dismiss(const char *text, tutorial_dismiss_t *dismiss)
{
	if (strcmp(text, "none") == 0) {
		*dismiss = TUTORIAL_DISMISS_NONE;
	} else if (strcmp(text, "mouse_press") == 0) {
		*dismiss = TUTORIAL_DISMISS_MOUSE_PRESS;
	} else if (strcmp(text, "mouse_release") == 0) {
		*dismiss = TUTORIAL_DISMISS_MOUSE_RELEASE;
	} else if (strcmp(text, "operation_error") == 0) {
		*dismiss = TUTORIAL_DISMISS_OPERATION_ERROR;
	} else {
		return false;
	}

	return true;
}

static bool parse_arrow(const char *text, int *arrow_id)
{
	if (strcmp(text, "instruction") == 0) {
		*arrow_id = AR_INS;
	} else if (strcmp(text, "challenge") == 0) {
		*arrow_id = AR_CHALLENGE;
	} else if (strcmp(text, "drop") == 0) {
		*arrow_id = AR_DROP;
	} else if (strcmp(text, "zero_flag") == 0 || strcmp(text, "zf") == 0) {
		*arrow_id = AR_ZF;
	} else if (strcmp(text, "code") == 0) {
		*arrow_id = AR_CODE;
	} else if (strcmp(text, "delete") == 0) {
		*arrow_id = AR_DEL;
	} else if (strcmp(text, "operand_two") == 0) {
		*arrow_id = AR_OP2;
	} else if (strcmp(text, "input_buffer") == 0) {
		*arrow_id = AR_IB;
	} else if (strcmp(text, "output_buffer") == 0) {
		*arrow_id = AR_OB;
	} else if (strcmp(text, "register") == 0) {
		*arrow_id = AR_REG;
	} else if (strcmp(text, "play") == 0) {
		*arrow_id = AR_PLAY;
	} else if (strcmp(text, "step") == 0) {
		*arrow_id = AR_STEP;
	} else if (strcmp(text, "fast") == 0) {
		*arrow_id = AR_FAST;
	} else if (strcmp(text, "error") == 0) {
		*arrow_id = AR_ERROR;
	} else if (strcmp(text, "immediate") == 0) {
		*arrow_id = AR_IMM_UP;
	} else {
		return false;
	}

	return true;
}

static bool parse_line_state(const char *text, int *line_state)
{
	if (text == NULL || line_state == NULL) {
		return false;
	}

	if (strcmp(text, "MISSING_BOTH") == 0) {
		*line_state = MISSING_BOTH;
	} else if (strcmp(text, "MISSING_OP1") == 0) {
		*line_state = MISSING_OP1;
	} else if (strcmp(text, "MISSING_OP2") == 0) {
		*line_state = MISSING_OP2;
	} else if (strcmp(text, "CHANGING_OP1") == 0) {
		*line_state = CHANGING_OP1;
	} else if (strcmp(text, "CHANGING_OP2") == 0) {
		*line_state = CHANGING_OP2;
	} else if (strcmp(text, "COMPLETE") == 0) {
		*line_state = COMPLETE;
	} else if (strcmp(text, "IN_EXECUTION") == 0) {
		*line_state = IN_EXECUTION;
	} else if (strcmp(text, "EXECUTED") == 0) {
		*line_state = EXECUTED;
	} else {
		return false;
	}

	return true;
}

static bool parse_operand_id(const char *text, int *operand_id)
{
	if (text == NULL || operand_id == NULL) {
		return false;
	}

	if (strcmp(text, "RAX") == 0) {
		*operand_id = RAX;
	} else if (strcmp(text, "RBX") == 0) {
		*operand_id = RBX;
	} else if (strcmp(text, "RCX") == 0) {
		*operand_id = RCX;
	} else if (strcmp(text, "RDX") == 0) {
		*operand_id = RDX;
	} else if (strcmp(text, "RDI") == 0) {
		*operand_id = RDI;
	} else if (strcmp(text, "IB") == 0) {
		*operand_id = IB;
	} else if (strcmp(text, "OB") == 0) {
		*operand_id = OB;
	} else {
		return false;
	}

	return true;
}

static bool parse_instruction_id(const char *text, int *instruction_id)
{
	if (text == NULL || instruction_id == NULL) {
		return false;
	}

	if (strcmp(text, "MOV") == 0) {
		*instruction_id = MOV;
	} else if (strcmp(text, "ADD") == 0) {
		*instruction_id = ADD;
	} else if (strcmp(text, "LABEL") == 0) {
		*instruction_id = LABEL;
	} else if (strcmp(text, "JMP") == 0) {
		*instruction_id = JMP;
	} else if (strcmp(text, "CMP") == 0) {
		*instruction_id = CMP;
	} else if (strcmp(text, "JE") == 0) {
		*instruction_id = JE;
	} else if (strcmp(text, "JNE") == 0) {
		*instruction_id = JNE;
	} else {
		return false;
	}

	return true;
}

static bool parse_instruction_highlights(char *text, int *mask)
{
	if (text == NULL || mask == NULL) {
		return false;
	}

	*mask = 0;
	char *token = strtok(text, ",");
	if (token == NULL) {
		return false;
	}

	while (token != NULL) {
		int instruction_id;
		if (!parse_instruction_id(trim(token), &instruction_id)) {
			return false;
		}
		*mask |= 1 << instruction_id;
		token = strtok(NULL, ",");
	}

	return *mask != 0;
}

static void copy_arrow_diagnostic_token(char *output, size_t output_size,
	                                    const char *token)
{
	if (output == NULL || output_size == 0) return;
	snprintf(output, output_size, "%s", token != NULL ? token : "");
}

static bool parse_arrow_list(const char *text,
	                         int parsed_ids[TUTORIAL_MAX_ARROWS],
	                         int *parsed_count,
	                         char *invalid_token,
	                         size_t invalid_token_size)
{
	if (text == NULL || parsed_ids == NULL || parsed_count == NULL) {
		return false;
	}
	while (isspace((unsigned char)*text)) text++;
	size_t text_length = strlen(text);
	while (text_length > 0 && isspace((unsigned char)text[text_length - 1])) {
		text_length--;
	}
	if (text_length == 0) {
		copy_arrow_diagnostic_token(invalid_token, invalid_token_size, "");
		return false;
	}
	/* "none" is valid only as the complete declaration, never as a list item. */
	if (text_length == 4 && strncmp(text, "none", 4) == 0) {
		*parsed_count = 0;
		return true;
	}
	char buffer[128];
	if (text_length >= sizeof(buffer)) {
		copy_arrow_diagnostic_token(invalid_token, invalid_token_size, text);
		return false;
	}
	memcpy(buffer, text, text_length);
	buffer[text_length] = '\0';
	int local_ids[TUTORIAL_MAX_ARROWS];
	int local_count = 0;
	char *cursor = buffer;
	while (true) {
		char *comma = strchr(cursor, ',');
		if (comma != NULL) *comma = '\0';
		char *token = trim(cursor);
		if (*token == '\0') {
			copy_arrow_diagnostic_token(invalid_token, invalid_token_size,
			                            token);
			return false;
		}
		int arrow_id;
		if (!parse_arrow(token, &arrow_id)) {
			copy_arrow_diagnostic_token(invalid_token, invalid_token_size,
			                            token);
			return false;
		}
		if (local_count >= TUTORIAL_MAX_ARROWS) {
			copy_arrow_diagnostic_token(invalid_token, invalid_token_size,
			                            token);
			return false;
		}
		/* Reject duplicate resolved IDs, including aliases such as zf/zero_flag. */
		for (int index = 0; index < local_count; index++) {
			if (local_ids[index] == arrow_id) {
				copy_arrow_diagnostic_token(invalid_token, invalid_token_size,
				                            token);
				return false;
			}
		}
		local_ids[local_count++] = arrow_id;
		if (comma == NULL) break;
		cursor = comma + 1;
	}
	memcpy(parsed_ids, local_ids, (size_t)local_count * sizeof(local_ids[0]));
	*parsed_count = local_count;
	return true;
}

static bool parse_arrows(tutorial_step_t *step, const char *text,
	                     char *invalid_token, size_t invalid_token_size)
{
	if (step == NULL) return false;
	int parsed_ids[TUTORIAL_MAX_ARROWS];
	int parsed_count = 0;
	if (!parse_arrow_list(text, parsed_ids, &parsed_count, invalid_token,
	                      invalid_token_size)) {
		return false;
	}
	memset(step->arrow_ids, 0, sizeof(step->arrow_ids));
	memcpy(step->arrow_ids, parsed_ids,
	       (size_t)parsed_count * sizeof(parsed_ids[0]));
	step->arrow_count = parsed_count;
	return true;
}

static bool parse_edit_exception(const char                *text,
                                 tutorial_edit_exception_t *exception)
{
	if (text == NULL || exception == NULL) {
		return false;
	}

	if (strcmp(text, "none") == 0) {
		*exception = TUTORIAL_EDIT_EXCEPTION_NONE;
	} else if (strcmp(text, "instruction") == 0) {
		*exception = TUTORIAL_EDIT_EXCEPTION_INSTRUCTION;
	} else if (strcmp(text, "last_line") == 0) {
		*exception = TUTORIAL_EDIT_EXCEPTION_LAST_LINE;
	} else if (strcmp(text, "last_operand_2") == 0) {
		*exception = TUTORIAL_EDIT_EXCEPTION_LAST_OPERAND_2;
	} else {
		return false;
	}

	return true;
}

static tutorial_step_t *find_step(const char *name)
{
	for (int index = 0; index < g_step_count; index++) {
		if (strcmp(g_steps[index].name, name) == 0) {
			return &g_steps[index];
		}
	}

	return NULL;
}

void tr_clear(void)
{
	tr_reset_presentation();
	tr_destroy_steps(g_steps, g_step_count);

	memset(g_steps, 0, sizeof(g_steps));

	g_step_count   = 0;
	g_current_step = NULL;
	g_review_suspended = false;
}

int tr_get_step_count(void) { return g_step_count; }

int tr_get_reviewable_step_count(void)
{
	int count = 0;
	for (int index = 0; index < g_step_count; index++) {
		if (g_steps[index].reviewable) count++;
	}
	return count;
}

const tutorial_step_t *tr_get_step(int index)
{
	if (index < 0 || index >= g_step_count) {
		return NULL;
	}

	return &g_steps[index];
}

const tutorial_step_t *tr_get_named_step(const char *name)
{
	return find_step(name);
}

bool tr_is_active(const char *name)
{
	tutorial_step_t *step = find_step(name);
	return step != NULL && step->active;
}

static bool tr_step_matches(const tutorial_step_t *step,
                            const cs_context_t *context,
                            bool ignore_execution_state)
{
	if (step == NULL || !step->active || context == NULL) {
		return false;
	}

	if (step->when_code_size >= 0 &&
	    step->when_code_size != context->code_size) {
		return false;
	}
	if (step->when_code_size_max >= 0 &&
	    context->code_size > step->when_code_size_max) {
		return false;
	}
	if (step->when_holding >= 0 &&
	    step->when_holding != context->holding_instruction) {
		return false;
	}
	if (step->when_held_instruction_id >= 0 &&
	    step->when_held_instruction_id != context->held_instruction_id) {
		return false;
	}
	if (step->when_held_instruction_not_id >= 0 &&
	    step->when_held_instruction_not_id == context->held_instruction_id) {
		return false;
	}
	if (step->when_operand_pending >= 0 &&
	    step->when_operand_pending != context->operand_pending) {
		return false;
	}
	if (step->when_operand_1_pending >= 0 &&
	    step->when_operand_1_pending != context->operand_1_pending) {
		return false;
	}
	if (step->when_operand_2_pending >= 0 &&
	    step->when_operand_2_pending != context->operand_2_pending) {
		return false;
	}
	if (step->when_first_operand_1_id >= 0 &&
	    step->when_first_operand_1_id != context->first_operand_1_id) {
		return false;
	}
	if (step->when_first_operand_2_id >= 0 &&
	    step->when_first_operand_2_id != context->first_operand_2_id) {
		return false;
	}
	if (step->when_last_operand_1_id >= 0 &&
	    step->when_last_operand_1_id != context->last_operand_1_id) {
		return false;
	}
	if (step->when_last_operand_2_id >= 0 &&
	    step->when_last_operand_2_id != context->last_operand_2_id) {
		return false;
	}
	if (step->when_last_line_state >= 0 &&
	    step->when_last_line_state != context->last_line_state) {
		bool execution_changed_line =
		    ignore_execution_state && step->when_last_line_state == COMPLETE &&
		    (context->last_line_state == IN_EXECUTION ||
		     context->last_line_state == EXECUTED);
		if (!execution_changed_line) {
			return false;
		}
	}
	if (step->when_code_sorted >= 0 &&
	    step->when_code_sorted != context->code_sorted) {
		return false;
	}
	if (step->when_play_state >= 0 &&
	    (!ignore_execution_state || step->when_play_state != 0) &&
	    step->when_play_state != context->playing) {
		return false;
	}
	if (step->when_won >= 0 &&
	    step->when_won != (context->won ? 1 : 0)) {
		return false;
	}
	if (step->when_operation_flag >= 0 &&
	    (!ignore_execution_state || step->when_operation_flag != NO_OPERATION) &&
	    step->when_operation_flag != context->operation_flag) {
		return false;
	}
	if (step->when_operation_error >= 0 &&
	    (!ignore_execution_state || step->when_operation_error != 0)) {
		bool has_error = context->operation_flag != NO_OPERATION &&
		                 context->operation_flag != MC_WIN;

		if (step->when_operation_error != (has_error ? 1 : 0)) {
			return false;
		}
	}

	return true;
}

bool tr_step_matches_current_state(const char         *name,
                                   const cs_context_t *context)
{
	return tr_step_matches(find_step(name), context, false);
}

const tutorial_step_t *tr_get_matching_step(const cs_context_t *context)
{
	if (context == NULL) {
		return NULL;
	}

	const tutorial_step_t *best_step = NULL;

	for (int index = 0; index < g_step_count; index++) {
		tutorial_step_t *candidate = &g_steps[index];

		if (!tr_step_matches_current_state(candidate->name, context)) {
			continue;
		}

		if (best_step == NULL || candidate->priority > best_step->priority) {
			best_step = candidate;
		}
	}

	return best_step;
}

void tr_deactivate(const char *name)
{
	tutorial_step_t *step = find_step(name);
	if (step != NULL) {
		step->active = false;
	}
}

static tx_text_box_options_t get_text_box_options(const tutorial_step_t *step)
{
	tx_text_box_options_t options = {
	    .position = TX_CENTER_UP_BOX,
	    .large_box = step->large_box,
	    .large_text = step->large_text,
	    .regions = (step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
	                step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE)
	                   ? TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
	                   : TX_TEXT_REGIONS_TUTORIAL_BODY,
	};

	switch (step->box) {
	case TUTORIAL_BOX_CENTER_UP:
		options.position = TX_CENTER_UP_BOX;
		break;
	case TUTORIAL_BOX_UPPER:
		options.position = TX_UPPER_BOX;
		break;
	case TUTORIAL_BOX_UPPER_RIGHT:
		options.position = TX_UPPER_RIGHT_BOX;
		break;
	case TUTORIAL_BOX_CENTER:
		options.position = TX_CENTER_BOX;
		break;
	case TUTORIAL_BOX_CENTER_RIGHT:
		options.position = TX_CENTER_RIGHT_BOX;
		break;
	case TUTORIAL_BOX_LOWER:
		options.position = TX_LOWER_BOX;
		break;
	case TUTORIAL_BOX_CODE:
		options.position = TX_CODE_BOX;
		break;
	case TUTORIAL_BOX_INSTRUCTION:
		options.position = TX_INS_BOX;
		break;
	}
	return options;
}

#ifdef TR_TUTORIAL_TESTING
tx_text_box_options_t tr_get_text_box_options_for_testing(
	const tutorial_step_t *step)
{
	assert(step != NULL);
	return get_text_box_options(step);
}
#endif

static const char *tr_text_for_language(const tutorial_step_t *step,
                                        l10n_language_t language)
{
	if (step == NULL) return NULL;
	if (step->text_representation == TUTORIAL_TEXT_LEGACY) {
		return step->text[0] != '\0' ? step->text : NULL;
	}
	if (step->text_representation != TUTORIAL_TEXT_MULTILINGUAL ||
	    (language != L10N_ENGLISH && language != L10N_SPANISH)) {
		return NULL;
	}
	return step->localized_text[(size_t)language];
}

const char *tr_get_step_source_text(
	const tutorial_step_t *step, l10n_language_t language)
{
	return tr_text_for_language(step, language);
}

static bool tr_create_step_text_message(tutorial_step_t *step,
                                        l10n_language_t language,
                                        uint64_t revision)
{
	const char *text = tr_text_for_language(step, language);
	if (step == NULL || text == NULL) return false;
	tx_text_box_options_t text_box = get_text_box_options(step);
	tx_text_layout_info_t layout = {0};
	tx_styled_text_t *replacement;
#ifdef TR_TUTORIAL_TESTING
	if (g_test_text_factory != NULL) {
		replacement = g_test_text_factory(&text_box, text, &layout);
	} else
#endif
	{
		replacement = tx_create_styled_text_box_message(&text_box, text, &layout);
	}
	texture_array_t *hint = NULL;
	bool needs_hint = step->text_representation == TUTORIAL_TEXT_MULTILINGUAL &&
	                  (step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
	                   step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE);
	if (needs_hint && revision != 0) {
#ifdef TR_TUTORIAL_TESTING
		if (g_test_hint_factory != NULL) {
			hint = g_test_hint_factory(language);
		} else
#endif
		{
			hint = tx_create_tutorial_dismiss_hint_for_language(language);
		}
	}
	texture_t *header = NULL;
	bool needs_header =
		step->text_representation == TUTORIAL_TEXT_MULTILINGUAL &&
		step->header != TUTORIAL_HEADER_NONE && revision != 0;
	if (needs_header) {
		header = tx_create_header_texture_for_language(
			get_header(step->header), language);
	}
	if (replacement == NULL ||
	    (needs_hint && revision != 0 && hint == NULL) ||
	    (needs_header && header == NULL)) {
		tr_free_presentation_assets(replacement, header, hint);
		fprintf(stderr, "tutorial step '%s': presentation asset creation failed\n",
		        step->name);
		return false;
	}
	if (layout.overflowed) {
		fprintf(stderr,
		        "tutorial step '%s' (%s) text overflows: requires %d rows, "
		        "box supports %d, overflow is %d row%s; candidate rejected\n",
		        step->name, l10n_language_code(language),
		        layout.required_rows, layout.visible_rows,
		        layout.overflow_rows,
		        layout.overflow_rows == 1 ? "" : "s");
		tr_free_presentation_assets(replacement, header, hint);
		return false;
	}
	tr_free_presentation_assets(step->text_message, step->text_header,
	                            step->text_dismiss_hint);
	step->text_message = replacement;
	step->text_header = header;
	step->text_dismiss_hint = hint;
	step->text_revision = revision;
	step->text_failed_revision = 0;
	step->text_language = language;
	return true;
}

static bool tr_refresh_step_text(tutorial_step_t *step)
{
	if (step == NULL || step->text_representation == TUTORIAL_TEXT_NONE) {
		return true;
	}
	l10n_language_t language =
	    step->text_representation == TUTORIAL_TEXT_LEGACY
	        ? L10N_ENGLISH
	        : l10n_current_language();
	uint64_t revision = l10n_revision();
	if (step->text_message != NULL && step->text_revision == revision &&
	    step->text_language == language) {
		return true;
	}
	if (revision == step->text_failed_revision) return false;
	step->text_failed_revision = revision;
	if (!tr_create_step_text_message(step, language, revision)) {
		fprintf(stderr,
		        "tutorial step '%s': localized text presentation refresh failed\n",
		        step->name);
		return false;
	}
	return true;
}

static int get_header(tutorial_header_t header) { return TX_NONE + header; }

void tr_render_step(const char *name)
{
	tutorial_step_t *step = find_step(name);
	if (step == NULL || !step->active) {
		return;
	}

	(void)tr_refresh_step_text(step);
	tx_text_box_options_t text_box = get_text_box_options(step);
	if (step->text_representation == TUTORIAL_TEXT_MULTILINGUAL) {
		tx_draw_styled_text_box_message_with_header(
			&text_box, step->text_message, step->text_header);
	} else {
		tx_draw_styled_text_box_message(&text_box, step->text_message,
		                                get_header(step->header));
	}
	if (step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS ||
	    step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE) {
		if (step->text_representation == TUTORIAL_TEXT_MULTILINGUAL) {
			if (step->text_dismiss_hint != NULL) {
				tx_draw_bottom_msg_texture(&text_box, step->text_dismiss_hint);
			} else {
				fprintf(stderr, "tutorial step '%s': dismissal hint unavailable\n",
				        step->name);
			}
		} else {
			tx_bottom_msg(&text_box, TX_MSG_CLICKANY);
		}
	}

	for (int index = 0; index < step->arrow_count; index++) {
			ar_display_arrow(step->arrow_ids[index],
			                 cw_get_challenge_highlight_limit());
	}

	if ((step->dismiss == TUTORIAL_DISMISS_MOUSE_PRESS && ms_left_pressed()) ||
	    (step->dismiss == TUTORIAL_DISMISS_MOUSE_RELEASE &&
	     ms_left_released())) {
		step->active = false;
		ms_reset_mouse_values();
	}
}

#define TUTORIAL_MULTILINGUAL_TEXT_CAPACITY 8192

typedef enum tutorial_text_block_t {
	TUTORIAL_TEXT_BLOCK_NONE,
	TUTORIAL_TEXT_BLOCK_LEGACY,
	TUTORIAL_TEXT_BLOCK_ENGLISH,
	TUTORIAL_TEXT_BLOCK_SPANISH
} tutorial_text_block_t;

static int tr_parse_text_marker(const char *text, bool *is_begin,
                                tutorial_text_block_t *block)
{
	if (text == NULL || is_begin == NULL || block == NULL) return -1;
	if (strcmp(text, "text_begin") == 0) {
		*is_begin = true;
		*block = TUTORIAL_TEXT_BLOCK_LEGACY;
		return 1;
	}
	if (strcmp(text, "text_end") == 0) {
		*is_begin = false;
		*block = TUTORIAL_TEXT_BLOCK_LEGACY;
		return 1;
	}
	if (strncmp(text, "text.", 5) != 0) return 0;
	size_t length = strlen(text);
	bool begin = length > 6 &&
	             strcmp(text + length - 6, "_begin") == 0;
	bool end = length > 4 &&
	           strcmp(text + length - 4, "_end") == 0;
	if (!begin && !end) return -1;
	size_t suffix_length = begin ? 6 : 4;
	size_t language_length = length - 5 - suffix_length;
	if (language_length != 2) return -1;
	const char *language = text + 5;
	if (strncmp(language, "en", 2) == 0) {
		*block = TUTORIAL_TEXT_BLOCK_ENGLISH;
	} else if (strncmp(language, "es", 2) == 0) {
		*block = TUTORIAL_TEXT_BLOCK_SPANISH;
	} else {
		return -1;
	}
	*is_begin = begin;
	return 1;
}

static bool tr_is_behavior_key_line(const char *line)
{
	char key[128];
	const char *equals = strchr(line, '=');
	if (equals == NULL) return false;
	size_t length = (size_t)(equals - line);
	if (length >= sizeof(key)) return false;
	memcpy(key, line, length);
	key[length] = '\0';
	char *trimmed = trim(key);
	if (strncmp(trimmed, "when.", 5) == 0 ||
	    strncmp(trimmed, "effects.", 8) == 0) {
		return true;
	}
	static const char *const keys[] = {
		"box", "box_size", "text_size", "header", "dismiss", "priority",
		"arrow", "arrows", "highlight", "highlight_instruction", "review",
		"enabled"
	};
	for (size_t index = 0; index < sizeof(keys) / sizeof(keys[0]); index++) {
		if (strcmp(trimmed, keys[index]) == 0) return true;
	}
	return false;
}

static bool tr_validate_tutorial_text(const char *text, size_t length)
{
	if (text == NULL || length == 0 || !u8_is_valid(text, length)) {
		return false;
	}
	for (size_t index = 0; index < length; index++) {
		unsigned char character = (unsigned char)text[index];
		if ((character < 0x20 &&
		     character != '\n' && character != '\t') ||
		    character == 0x7f) {
			return false;
		}
	}
	const char *line = text;
	while (line < text + length) {
		const char *line_end = memchr(line, '\n',
		                              (size_t)(text + length - line));
		size_t line_length = line_end != NULL
		                         ? (size_t)(line_end - line)
		                         : (size_t)(text + length - line);
		while (line_length > 0 &&
		       (*line == ' ' || *line == '\t')) {
			line++;
			line_length--;
		}
		if (line_length > 0 && *line == '@') {
			static const char *const prefixes[] = {
				"@syntax ", "@directive ", "@warning "
			};
			bool recognized = false;
			for (size_t index = 0;
			     index < sizeof(prefixes) / sizeof(prefixes[0]); index++) {
				size_t prefix_length = strlen(prefixes[index]);
				if (line_length > prefix_length &&
				    strncmp(line, prefixes[index], prefix_length) == 0) {
					const char *content = line + prefix_length;
					while (content < line + line_length &&
					       (*content == ' ' || *content == '\t')) {
						content++;
					}
					recognized = content < line + line_length;
					break;
				}
			}
			if (!recognized) return false;
		}
		if (line_end == NULL) break;
		line = line_end + 1;
	}
	return true;
}

static bool tr_append_text_line(char *buffer, size_t *used,
                               size_t *line_count, const char *line,
                               size_t line_length)
{
	if (buffer == NULL || used == NULL || line_count == NULL ||
	    line == NULL) {
		return false;
	}
	size_t separator = *line_count == 0 ? 0 : 1;
	if (*used > TUTORIAL_MULTILINGUAL_TEXT_CAPACITY - separator ||
	    line_length >= TUTORIAL_MULTILINGUAL_TEXT_CAPACITY -
	                       *used - separator) {
		return false;
	}
	if (separator != 0) buffer[(*used)++] = '\n';
	memcpy(buffer + *used, line, line_length);
	*used += line_length;
	buffer[*used] = '\0';
	(*line_count)++;
	return true;
}

static bool tr_parse_tutorial_stream(FILE *file, const char *source_name,
                                     tutorial_step_t *steps,
                                     int *parsed_step_count)
{
#ifdef TR_TUTORIAL_TESTING
	g_test_parse_count++;
#endif
	if (file == NULL || source_name == NULL || steps == NULL ||
	    parsed_step_count == NULL) {
		return false;
	}
	*parsed_step_count = 0;
	char             line[512];
	tutorial_step_t *step         = NULL;
	bool             step_enabled[TUTORIAL_MAX_STEPS] = {false};
	tutorial_text_block_t reading_text = TUTORIAL_TEXT_BLOCK_NONE;
	bool             arrow_key_seen = false;
	bool             review_key_seen = false;
	bool             enabled_key_seen = false;
	size_t           text_line_count = 0;
	size_t           text_length = 0;
	char             text_buffer[TUTORIAL_MULTILINGUAL_TEXT_CAPACITY];
	text_buffer[0] = '\0';

	while (fgets(line, sizeof(line), file) != NULL) {
		if (strchr(line, '\n') == NULL && !feof(file)) {
			fprintf(stderr, "%s: line exceeds parser buffer\n", source_name);
			goto invalid;
		}
		char   raw_line[sizeof(line)];
		size_t raw_length = strcspn(line, "\r\n");
		memcpy(raw_line, line, raw_length);
		raw_line[raw_length] = '\0';
		line[raw_length] = '\0';
		char *text = trim(line);
		size_t trimmed_length = strlen(text);
		char *closing_bracket = strchr(text, ']');

		if (!reading_text && trimmed_length > 0 &&
		    (text[0] == '#' || text[0] == ';')) {
			continue;
		}
		if (!reading_text && text[0] == '[' &&
		    !(trimmed_length >= 2 &&
		      closing_bracket == text + trimmed_length - 1)) {
			fprintf(stderr, "%s: malformed section header\n", source_name);
			goto invalid;
		}
		if (trimmed_length >= 2 && text[0] == '[' &&
		    closing_bracket == text + trimmed_length - 1 &&
		    strcmp(text, "[tutorial]") != 0) {
			if (reading_text != TUTORIAL_TEXT_BLOCK_NONE) {
				fprintf(stderr,
				        "%s step '%s' "
				        "is missing its text block end delimiter\n",
				        source_name, step != NULL ? step->name : "unknown");
				goto invalid;
			}

			if (*parsed_step_count == TUTORIAL_MAX_STEPS) {
				fprintf(stderr, "%s: exceeds maximum step count\n", source_name);
				goto invalid;
			}

			step = &steps[(*parsed_step_count)++];
			memset(step, 0, sizeof(*step));
			step_enabled[*parsed_step_count - 1] = true;
			sscanf(text, "[%63[^]]]", step->name);
			step->priority                     = 0;
			step->large_box                    = false;
			step->large_text                   = false;
			step->arrow_count                  = 0;
			arrow_key_seen                     = false;
			review_key_seen                    = false;
			enabled_key_seen                   = false;
			step->when_code_size               = -1;
			step->when_code_size_max           = -1;
			step->when_holding                 = -1;
			step->when_held_instruction_id     = -1;
			step->when_held_instruction_not_id = -1;
			step->when_operand_pending         = -1;
			step->when_operand_1_pending       = -1;
			step->when_operand_2_pending       = -1;
			step->when_first_operand_1_id      = -1;
			step->when_first_operand_2_id      = -1;
			step->when_last_operand_1_id       = -1;
			step->when_last_operand_2_id       = -1;
			step->when_last_line_state         = -1;
			step->when_code_sorted             = -1;
			step->when_play_state              = -1;
			step->when_won                     = -1;
			step->when_operation_flag          = -1;
			step->when_operation_error         = -1;
			step->effect_code_editable         = -1;
			step->effect_code_editable_exception =
			    TUTORIAL_EDIT_EXCEPTION_UNSET;
			step->effect_buffer_selectable   = -1;
			step->effect_register_selectable = -1;
			step->effect_arrange_enabled     = -1;
			step->effect_delete_enabled      = -1;
			step->highlight_targets          = 0;
			step->highlight_instruction_mask = 0;
			step->active                     = true;
			continue;
		}

		if (step == NULL) {
			if (trimmed_length > 0 && text[0] == 't') {
				bool is_begin = false;
				tutorial_text_block_t block = TUTORIAL_TEXT_BLOCK_NONE;
				if (tr_parse_text_marker(text, &is_begin, &block) != 0) {
					fprintf(stderr, "%s: tutorial text block appears outside a step\n",
					        source_name);
					goto invalid;
				}
			}
			continue;
		}

		bool is_begin = false;
		tutorial_text_block_t marker_block = TUTORIAL_TEXT_BLOCK_NONE;
		int marker_status = tr_parse_text_marker(text, &is_begin, &marker_block);
		if (marker_status < 0) {
			fprintf(stderr,
			        "%s step '%s': unknown or malformed tutorial text language block\n",
			        source_name, step->name);
			goto invalid;
		}
		if (reading_text != TUTORIAL_TEXT_BLOCK_NONE) {
			if (marker_status == 1) {
				if (is_begin) {
					fprintf(stderr,
					        "%s step '%s': nested or mixed tutorial text block\n",
					        source_name, step->name);
					goto invalid;
				}
				if (marker_block != reading_text) {
					fprintf(stderr,
					        "%s step '%s': mismatched tutorial text end delimiter\n",
					        source_name, step->name);
					goto invalid;
				}
				if (!tr_validate_tutorial_text(text_buffer, text_length)) {
					fprintf(stderr,
					        "%s step '%s': %s tutorial text is empty, invalid UTF-8, or has invalid markup\n",
					        source_name, step->name,
					        reading_text == TUTORIAL_TEXT_BLOCK_LEGACY
					            ? "legacy" : "multilingual");
					goto invalid;
				}
				if (reading_text == TUTORIAL_TEXT_BLOCK_LEGACY) {
					if (text_length >= sizeof(step->text)) {
						fprintf(stderr,
						        "%s step '%s': legacy text exceeds %zu bytes\n",
						        source_name, step->name,
						        sizeof(step->text) - 1);
						goto invalid;
					}
					memcpy(step->text, text_buffer, text_length + 1);
				} else {
					size_t language =
					    reading_text == TUTORIAL_TEXT_BLOCK_ENGLISH ? 0 : 1;
					step->localized_text[language] =
					    malloc(text_length + 1);
					if (step->localized_text[language] == NULL) {
						fprintf(stderr,
						        "%s step '%s': localized text allocation failed\n",
						        source_name, step->name);
						goto invalid;
					}
					memcpy(step->localized_text[language], text_buffer,
					       text_length + 1);
				}
				reading_text = TUTORIAL_TEXT_BLOCK_NONE;
				text_length = 0;
				text_line_count = 0;
				text_buffer[0] = '\0';
				continue;
			}
			if (tr_is_behavior_key_line(text)) {
				fprintf(stderr,
				        "%s step '%s': behavior key is not allowed inside tutorial text\n",
				        source_name, step->name);
				goto invalid;
			}
			if (!tr_append_text_line(text_buffer, &text_length,
			                         &text_line_count, raw_line, raw_length)) {
				fprintf(stderr,
				        "%s step '%s': tutorial text exceeds %d bytes\n",
				        source_name, step->name,
				        TUTORIAL_MULTILINGUAL_TEXT_CAPACITY - 1);
				goto invalid;
			}
			continue;
		}
		if (marker_status == 1) {
			if (!is_begin) {
				fprintf(stderr,
				        "%s step '%s': tutorial text end delimiter without a matching begin\n",
				        source_name, step->name);
				goto invalid;
			}
			if (marker_block == TUTORIAL_TEXT_BLOCK_LEGACY) {
				if (step->text_representation != TUTORIAL_TEXT_NONE) {
					fprintf(stderr,
					        "%s step '%s': duplicate or mixed legacy/tutorial text representation\n",
					        source_name, step->name);
					goto invalid;
				}
				step->text_representation = TUTORIAL_TEXT_LEGACY;
			} else {
				if (step->text_representation == TUTORIAL_TEXT_LEGACY) {
					fprintf(stderr,
					        "%s step '%s': legacy and multilingual tutorial text cannot be mixed\n",
					        source_name, step->name);
					goto invalid;
				}
				step->text_representation = TUTORIAL_TEXT_MULTILINGUAL;
				size_t language =
				    marker_block == TUTORIAL_TEXT_BLOCK_ENGLISH ? 0 : 1;
				if (step->localized_text[language] != NULL) {
					fprintf(stderr,
					        "%s step '%s': duplicate %s tutorial text block\n",
					        source_name, step->name,
					        language == 0 ? "English" : "Spanish");
					goto invalid;
				}
			}
			reading_text = marker_block;
			text_line_count = 0;
			text_length = 0;
			text_buffer[0] = '\0';
			continue;
		}

		char *equals = strchr(text, '=');
		if (equals == NULL) {
			if (trimmed_length > 0) {
				fprintf(stderr,
				        "%s step '%s': unknown tutorial property '%s'\n",
				        source_name, step->name, text);
				goto invalid;
			}
			continue;
		}

		*equals     = '\0';
		char *key   = trim(text);
		char *value = trim(equals + 1);

		if (strcmp(key, "enabled") == 0) {
			if (enabled_key_seen) {
				fprintf(stderr,
				        "%s step '%s': duplicate enabled declaration\n",
				        source_name, step->name);
				goto invalid;
			}
			enabled_key_seen = true;
			int enabled = 0;
			if (!parse_effect_bool(value, &enabled)) {
				fprintf(stderr,
				        "%s step '%s': enabled must be 0 or 1\n",
				        source_name, step->name);
				goto invalid;
			}
			step_enabled[*parsed_step_count - 1] = enabled != 0;
		}
		else if (strcmp(key, "review") == 0) {
			if (review_key_seen) {
				fprintf(stderr,
				        "%s step '%s': duplicate review declaration\n",
				        source_name, step->name);
				goto invalid;
			}
			review_key_seen = true;
			int reviewable = 0;
			if (!parse_effect_bool(value, &reviewable)) {
				fprintf(stderr,
				        "%s step '%s': review must be 0 or 1\n",
				        source_name, step->name);
				goto invalid;
			}
			step->reviewable = reviewable != 0;
		}
		else if (strcmp(key, "box") == 0) {
			if (!parse_box(value, &step->box)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "box_size") == 0) {
			if (strcmp(value, "large") == 0) {
				step->large_box = true;
			} else if (strcmp(value, "normal") == 0) {
				step->large_box = false;
			} else {
				goto invalid;
			}
		}
		else if (strcmp(key, "text_size") == 0) {
			if (strcmp(value, "large") == 0) {
				step->large_text = true;
			} else {
				goto invalid;
			}
		}
		else if (strcmp(key, "header") == 0) {
			if (!parse_header(value, &step->header)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "dismiss") == 0) {
			if (!parse_dismiss(value, &step->dismiss)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "priority") == 0) {
			char *end      = NULL;
			long  priority = strtol(value, &end, 10);

			if (end == value || *end != '\0') {
				goto invalid;
			}

			if (priority < 0 || priority > 1000) {
				goto invalid;
			}

			step->priority = (int)priority;
		}
		else if (strcmp(key, "arrow") == 0) {
			char invalid_token[128] = {0};
			if (arrow_key_seen || !parse_arrows(
			        step, value, invalid_token, sizeof(invalid_token))) {
				fprintf(stderr,
				        "%s step '%s': invalid arrow declaration near token \"%s\"%s\n",
				        source_name, step->name,
				        arrow_key_seen ? value : invalid_token,
				        arrow_key_seen ? " (duplicate key)" : "");
				goto invalid;
			}
			arrow_key_seen = true;
		}
		else if (strcmp(key, "arrows") == 0) {
			char invalid_token[128] = {0};
			if (arrow_key_seen || !parse_arrows(
			        step, value, invalid_token, sizeof(invalid_token))) {
				fprintf(stderr,
				        "%s step '%s': invalid arrow declaration near token \"%s\"%s\n",
				        source_name, step->name,
				        arrow_key_seen ? value : invalid_token,
				        arrow_key_seen ? " (duplicate key)" : "");
				goto invalid;
			}
			arrow_key_seen = true;
		}
		else if (strcmp(key, "highlight") == 0) {
			if (!tr_parse_highlights(value, &step->highlight_targets)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "highlight_instruction") == 0) {
			if (!parse_instruction_highlights(
			    value, &step->highlight_instruction_mask)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.code_size") == 0) {
			step->when_code_size = atoi(value);
		}
		else if (strcmp(key, "when.code_size_max") == 0) {
			step->when_code_size_max = atoi(value);
		}
		else if (strcmp(key, "when.holding") == 0) {
			step->when_holding = atoi(value);
		}
		else if (strcmp(key, "when.held_instruction") == 0) {
			if (!parse_instruction_id(value, &step->when_held_instruction_id)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.held_instruction_not") == 0) {
			if (!parse_instruction_id(value,
			                          &step->when_held_instruction_not_id)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.operand_pending") == 0) {
			step->when_operand_pending = atoi(value);
		}
		else if (strcmp(key, "when.operand_1_pending") == 0) {
			step->when_operand_1_pending = atoi(value);
		}
		else if (strcmp(key, "when.operand_2_pending") == 0) {
			step->when_operand_2_pending = atoi(value);
		}
		else if (strcmp(key, "when.last_operand_1") == 0) {
			if (!parse_operand_id(value, &step->when_last_operand_1_id)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.first_operand_1") == 0) {
			if (!parse_operand_id(value, &step->when_first_operand_1_id)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.first_operand_2") == 0) {
			if (!parse_operand_id(value, &step->when_first_operand_2_id)) {
				goto invalid;
			}
		}

		else if (strcmp(key, "when.last_operand_2") == 0) {
			if (!parse_operand_id(value, &step->when_last_operand_2_id)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.last_line_state") == 0) {
			if (!parse_line_state(value, &step->when_last_line_state)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.code_sorted") == 0) {
			step->when_code_sorted = atoi(value);
		}
		else if (strcmp(key, "when.play_state") == 0) {
			step->when_play_state = atoi(value);
		}
		else if (strcmp(key, "when.won") == 0) {
			if (!parse_effect_bool(value, &step->when_won)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "when.operation_flag") == 0) {
			step->when_operation_flag = atoi(value);
		}
		else if (strcmp(key, "when.operation_error") == 0) {
			if (!parse_effect_bool(value, &step->when_operation_error)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.code_editable") == 0) {
			if (!parse_effect_bool(value, &step->effect_code_editable)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.code_editable_exception") == 0) {
			if (!parse_edit_exception(value,
			                          &step->effect_code_editable_exception)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.buffer_selectable") == 0) {
			if (!parse_effect_bool(value, &step->effect_buffer_selectable)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.register_selectable") == 0) {
			if (!parse_effect_bool(value, &step->effect_register_selectable)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.arrange_enabled") == 0) {
			if (!parse_effect_bool(value, &step->effect_arrange_enabled)) {
				goto invalid;
			}
		}
		else if (strcmp(key, "effects.delete_enabled") == 0) {
			if (!parse_effect_bool(value, &step->effect_delete_enabled)) {
				goto invalid;
			}
		} else {
			fprintf(stderr,
			        "%s step '%s': unknown tutorial property '%s'\n",
			        source_name, step->name, key);
			goto invalid;
		}
	}

	if (reading_text != TUTORIAL_TEXT_BLOCK_NONE) {
		fprintf(stderr,
		        "%s step '%s': tutorial text is missing its end delimiter\n",
		        source_name, step != NULL ? step->name : "unknown");
		goto invalid;
	}

	if (*parsed_step_count == 0) return false;
	for (int index = 0; index < *parsed_step_count; index++) {
		step = &steps[index];
		if (step->text_representation == TUTORIAL_TEXT_MULTILINGUAL) {
			if (step->localized_text[0] == NULL) {
				fprintf(stderr,
				        "%s step '%s': missing English multilingual tutorial text block\n",
				        source_name, step->name);
				goto invalid;
			}
			if (step->localized_text[1] == NULL) {
				fprintf(stderr,
				        "%s step '%s': missing Spanish multilingual tutorial text block\n",
				        source_name, step->name);
				goto invalid;
			}
		}
		if (step->reviewable) {
			if (step->text_representation == TUTORIAL_TEXT_NONE) {
				fprintf(stderr,
				        "%s step '%s': reviewable step has no tutorial text\n",
				        source_name, step->name);
				goto invalid;
			}
			for (int language_index = 0;
			     language_index < TR_LANGUAGE_COUNT; language_index++) {
				l10n_language_t review_language =
				    (l10n_language_t)language_index;
				const char *source =
				    tr_get_step_source_text(step, review_language);
				char *filtered = NULL;
				if (source == NULL ||
				    !tx_filter_tutorial_review_text(source, &filtered)) {
					fprintf(stderr,
					        "%s step '%s': review text could not be filtered\n",
					        source_name, step->name);
					free(filtered);
					goto invalid;
				}
				bool has_content = filtered[0] != '\0';
				free(filtered);
				if (!has_content) {
					fprintf(stderr,
					        "%s step '%s': review text is empty after excluding directives (%s)\n",
					        source_name, step->name,
					        language_index == L10N_ENGLISH
					            ? "English" : "Spanish");
					goto invalid;
				}
			}
		}
		l10n_language_t language =
		    step->text_representation == TUTORIAL_TEXT_LEGACY
		        ? L10N_ENGLISH
		        : l10n_current_language();
		if (step_enabled[index] &&
		    !tr_create_step_text_message(step, language, l10n_revision())) {
			fprintf(stderr,
			        "%s step '%s': %s tutorial text presentation could not be created\n",
			        source_name, step->name,
			        step->text_representation == TUTORIAL_TEXT_LEGACY
			            ? "legacy" : "multilingual");
			goto invalid;
		}
	}

	int retained_step_count = 0;
	for (int index = 0; index < *parsed_step_count; index++) {
		if (!step_enabled[index]) {
			tr_destroy_steps(&steps[index], 1);
			memset(&steps[index], 0, sizeof(steps[index]));
			continue;
		}
		if (retained_step_count != index) {
			steps[retained_step_count] = steps[index];
			memset(&steps[index], 0, sizeof(steps[index]));
		}
		retained_step_count++;
	}
	*parsed_step_count = retained_step_count;
	return true;

invalid:
	fprintf(stderr, "%s: invalid tutorial metadata\n", source_name);
	return false;
}

static void tr_commit_steps(tutorial_step_t *steps, int step_count)
{
	tr_clear();
	memcpy(g_steps, steps, (size_t)step_count * sizeof(steps[0]));
	memset(steps, 0, (size_t)step_count * sizeof(steps[0]));
	g_step_count = step_count;
	g_current_step = NULL;
}

bool tr_load_level(int level_id)
{
	char relative_path[64];
	char path[512];
	snprintf(relative_path, sizeof(relative_path), TUTORIAL_PATH_FORMAT,
	         level_id);
	ax_get_resource_path(path, sizeof(path), relative_path);
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		fprintf(stderr, "%s: could not open tutorial resource\n", path);
		return false;
	}
	tutorial_step_t parsed[TUTORIAL_MAX_STEPS] = {0};
	int parsed_step_count = 0;
	bool loaded = tr_parse_tutorial_stream(
	    file, path, parsed, &parsed_step_count);
	if (fclose(file) != 0 && loaded) {
		fprintf(stderr, "%s: tutorial resource close failed\n", path);
		loaded = false;
	}
	if (loaded) {
		tr_commit_steps(parsed, parsed_step_count);
	} else {
		tr_destroy_steps(parsed, parsed_step_count);
	}
	return loaded;
}

#ifdef TR_TUTORIAL_TESTING
bool tr_load_tutorial_stream_for_testing(FILE *file, const char *fixture_name)
{
	tutorial_step_t parsed[TUTORIAL_MAX_STEPS] = {0};
	int parsed_step_count = 0;
	bool loaded = tr_parse_tutorial_stream(
	    file, fixture_name, parsed, &parsed_step_count);
	if (loaded) {
		tr_commit_steps(parsed, parsed_step_count);
	} else {
		tr_destroy_steps(parsed, parsed_step_count);
	}
	return loaded;
}
#endif
