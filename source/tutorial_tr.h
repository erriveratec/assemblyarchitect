#ifndef TUTORIAL_TR_H
#define TUTORIAL_TR_H

#include <stdbool.h>
#include <stdint.h>
#include "draw_dw.h"
#include "localization_l10n.h"
#include "text_tx.h"

#define TUTORIAL_STEP_NAME_LENGTH 64
#define TUTORIAL_STEP_TEXT_LENGTH 256
#define TUTORIAL_MAX_ARROWS 4

#include "gameplay/code_state_cs.h"

typedef enum tutorial_box_t {
    TUTORIAL_BOX_CENTER_UP,
    TUTORIAL_BOX_UPPER,
    TUTORIAL_BOX_UPPER_RIGHT,
    TUTORIAL_BOX_CENTER,
    TUTORIAL_BOX_CENTER_RIGHT,
    TUTORIAL_BOX_LOWER,
    TUTORIAL_BOX_CODE,
    TUTORIAL_BOX_INSTRUCTION
} tutorial_box_t;

typedef enum tutorial_header_t {
    TUTORIAL_HEADER_NONE,
    TUTORIAL_HEADER_SYSTEM_MESSAGE,
    TUTORIAL_HEADER_SYSTEM_NOTICE,
    TUTORIAL_HEADER_SYSTEM_WARNING,
    TUTORIAL_HEADER_INSTRUCTION
} tutorial_header_t;

typedef enum tutorial_dismiss_t {
    TUTORIAL_DISMISS_NONE,
    TUTORIAL_DISMISS_MOUSE_PRESS,
    TUTORIAL_DISMISS_MOUSE_RELEASE,
    TUTORIAL_DISMISS_OPERATION_ERROR
} tutorial_dismiss_t;

typedef enum tutorial_edit_exception_t {
    TUTORIAL_EDIT_EXCEPTION_UNSET = -1,
    TUTORIAL_EDIT_EXCEPTION_NONE,
    TUTORIAL_EDIT_EXCEPTION_INSTRUCTION,
    TUTORIAL_EDIT_EXCEPTION_LAST_LINE,
    TUTORIAL_EDIT_EXCEPTION_LAST_OPERAND_2
} tutorial_edit_exception_t;

typedef enum tutorial_highlight_t {
    TUTORIAL_HIGHLIGHT_CHALLENGE = 1 << 0,
    TUTORIAL_HIGHLIGHT_INPUT_BUFFER = 1 << 1,
    TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER = 1 << 2,
    TUTORIAL_HIGHLIGHT_REGISTERS = 1 << 3,
    TUTORIAL_HIGHLIGHT_CODE_BOX = 1 << 4,
    TUTORIAL_HIGHLIGHT_IMMEDIATES = 1 << 5,
    TUTORIAL_HIGHLIGHT_STEP = 1 << 6,
    TUTORIAL_HIGHLIGHT_FAST = 1 << 7,
    TUTORIAL_HIGHLIGHT_ZERO_FLAG = 1 << 8
} tutorial_highlight_t;

#define TUTORIAL_MAX_ARROWS 4

typedef enum tutorial_text_representation_t {
    TUTORIAL_TEXT_NONE,
    TUTORIAL_TEXT_LEGACY,
    TUTORIAL_TEXT_MULTILINGUAL
} tutorial_text_representation_t;

typedef struct tutorial_step_t {
    char name[TUTORIAL_STEP_NAME_LENGTH];
    char text[TUTORIAL_STEP_TEXT_LENGTH];
    char *localized_text[2];
    tutorial_text_representation_t text_representation;
    tx_styled_text_t *text_message;
    /* Owned localized header and hint for multilingual steps. */
    texture_t *text_header;
    texture_array_t *text_dismiss_hint;
    uint64_t text_revision;
    uint64_t text_failed_revision;
    l10n_language_t text_language;
    int priority;
    tutorial_box_t box;
    bool large_box;
    bool large_text;
    tutorial_header_t header;
    tutorial_dismiss_t dismiss;
    int arrow_ids[TUTORIAL_MAX_ARROWS];
    int arrow_count;
    int when_code_size;
    int when_code_size_max;
    int when_holding;
    int when_held_instruction_id;
    int when_held_instruction_not_id;
    int when_operand_pending;
    int when_operand_1_pending;
    int when_operand_2_pending;
    int when_first_operand_1_id;
    int when_first_operand_2_id;
    int when_last_operand_1_id;
    int when_last_operand_2_id;
    int when_last_line_state;
    int when_code_sorted;
    int when_play_state;
    int when_won;
    int when_operation_flag;
    int when_operation_error;
    int effect_code_editable;
    tutorial_edit_exception_t effect_code_editable_exception;
    int effect_buffer_selectable;
    int effect_register_selectable;
    int effect_arrange_enabled;
    int effect_delete_enabled;
    int highlight_targets;
    int highlight_instruction_mask;
    bool active;
    bool reviewable;
} tutorial_step_t;

typedef struct tutorial_state_t {
    int code_size;
    bool holding;
    bool operand_pending;
    bool code_sorted;
    bool play_state;
    int operation_flag;
} tutorial_state_t;

bool tr_load_level(int level_id);
void tr_clear(void);
/* The app-wide setting survives level clear/load; tutorials default to enabled. */
void tr_set_tutorials_enabled(bool enabled);
bool tr_are_tutorials_enabled(void);
int tr_get_step_count(void);
int tr_get_reviewable_step_count(void);
/* Steps and their presentation assets are borrowed until the next load/clear. */
const tutorial_step_t *tr_get_step(int index);
const tutorial_step_t *tr_get_named_step(const char *name);
/* Source text is borrowed until tutorial load/clear and uses the same legacy
 * English and bilingual language-selection rules as normal tutorial text. */
const char *tr_get_step_source_text(
    const tutorial_step_t *step, l10n_language_t language);
/* Review suspension hides guidance and suppresses tutorial updates without
 * deactivating steps; resume by setting false before the next level frame. */
void tr_set_review_suspended(bool suspended);
bool tr_is_review_suspended(void);
bool tr_is_active(const char *name);
void tr_deactivate(const char *name);
void tr_render_step(const char *name);


bool tr_step_matches_current_state(
    const char *name,
    const cs_context_t *context
);

const tutorial_step_t *tr_get_matching_step(
    const cs_context_t *context
);

const tutorial_step_t *tr_update(
    const cs_context_t *context
);
void tr_render_current(void);


#endif
