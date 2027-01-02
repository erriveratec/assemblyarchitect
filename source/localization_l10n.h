#ifndef LOCALIZATION_L10N_H
#define LOCALIZATION_L10N_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum l10n_language_t {
	L10N_ENGLISH,
	L10N_SPANISH
} l10n_language_t;

typedef enum l10n_key_t {
	L10N_KEY_LANGUAGE_ENGLISH,
	L10N_KEY_LANGUAGE_SPANISH,
	L10N_KEY_MENU_ESCAPE_FULLSCREEN,
	L10N_KEY_MENU_ESCAPE_HEADING,
	L10N_KEY_MENU_ESCAPE_LANGUAGE,
	L10N_KEY_MENU_ESCAPE_QUIT,
	L10N_KEY_MENU_ESCAPE_RESUME,
	L10N_KEY_MENU_ESCAPE_WINDOWED,
	L10N_KEY_MENU_LANGUAGE_HEADING,
	L10N_KEY_MENU_ESCAPE_SETTINGS,
	L10N_KEY_MENU_SETTINGS_HEADING,
	L10N_KEY_MENU_SETTINGS_TUTORIALS_ON,
	L10N_KEY_MENU_SETTINGS_TUTORIALS_OFF,
	L10N_KEY_MESSAGE_READY,
	L10N_KEY_MESSAGE_CLICK_ANYWHERE,
	L10N_KEY_MESSAGE_CLICK_TO_CONTINUE,
	L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING,
	L10N_KEY_NAVIGATION_BACK,
	L10N_KEY_NAVIGATION_CONTINUE,
	L10N_KEY_SCREEN_TITLE_PROMPT,
	L10N_KEY_SCREEN_PLAYER_HEADING,
	L10N_KEY_SCREEN_PLAYER_LORE_EXECUTOR,
	L10N_KEY_SCREEN_PLAYER_LORE_OPERATIVE,
	L10N_KEY_SCREEN_PLAYER_LORE_HANDLER,
	L10N_KEY_SCREEN_SECTOR_HEADING,
	L10N_KEY_SCREEN_SECTOR_LABEL,
	L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE,
	L10N_KEY_SCREEN_SECTOR_NAME_JUMP_FLOW,
	L10N_KEY_SCREEN_SECTOR_NAME_COMPUTATION,
	L10N_KEY_SCREEN_SECTOR_NAME_BRANCHING,
	L10N_KEY_SCREEN_SECTOR_NAME_ADVANCED,
	L10N_KEY_SCREEN_LEVEL_HEADING,
	L10N_KEY_STAGE_BUTTON_RESET,
	L10N_KEY_DIALOG_RESET_HEADING,
	L10N_KEY_DIALOG_RESET_QUESTION,
	L10N_KEY_TUTORIAL_REVIEW_SHOW,
	L10N_KEY_TUTORIAL_REVIEW_PREVIOUS,
	L10N_KEY_TUTORIAL_REVIEW_NEXT,
	L10N_KEY_TUTORIAL_REVIEW_CLOSE,
	L10N_KEY_COMMON_NO,
	L10N_KEY_COMMON_YES,
	L10N_KEY_RESULT_ACTION_INSPECT,
	L10N_KEY_RESULT_HEADING_COMPLETED,
	L10N_KEY_RESULT_HEADING_FAILED,
	L10N_KEY_RESULT_HEADING_INCONCLUSIVE,
	L10N_KEY_RESULT_MESSAGE_SUCCESS,
	L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY,
	L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED,
	L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED,
	L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT,
	L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED,
	L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED,
	L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE,
	L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED,
	L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE,
	L10N_KEY_PANEL_REGISTERS_HEADING,
	L10N_KEY_PANEL_IMMEDIATES_HEADING,
	L10N_KEY_PANEL_INSTRUCTIONS_HEADING,
	L10N_KEY_DIALOG_SYSTEM_MESSAGE_HEADING,
	L10N_KEY_DIALOG_SYSTEM_NOTICE_HEADING,
	L10N_KEY_DIALOG_SYSTEM_WARNING_HEADING,
	L10N_KEY_DIALOG_INSTRUCTION_HEADING,
	L10N_KEY_COUNT
} l10n_key_t;

typedef enum l10n_status_t {
	L10N_OK,
	L10N_FALLBACK,
	L10N_MISSING,
	L10N_INVALID_ARGUMENT,
	L10N_NOT_INITIALIZED,
	L10N_UNAVAILABLE,
	L10N_ALREADY_INITIALIZED,
	L10N_ERROR
} l10n_status_t;

typedef struct l10n_result_t {
	l10n_status_t status;
	const char *text;
} l10n_result_t;

/* Paths are borrowed for the call. English must contain all registered keys;
 * additional keys are allowed. An invalid or missing Spanish catalog is
 * reported and leaves Spanish unavailable, but an incomplete one can fall back
 * to English. A second init is rejected without changing the existing service. */
l10n_status_t l10n_init(const char *english_path, const char *spanish_path);
void l10n_shutdown(void);
const char *l10n_language_code(l10n_language_t language);
bool l10n_language_from_code(const char *code, l10n_language_t *language);
l10n_language_t l10n_current_language(void);
l10n_status_t l10n_set_language(l10n_language_t language);
/* Changes after each successful change to a different active language.
 * Starts at 1 after init, wraps from UINT64_MAX to 1, and resets on shutdown.
 * Consumers compare for equality and do not depend on consecutive values. */
uint64_t l10n_revision(void);

/* Resolves a registered key using an explicit language without changing the
 * active language. Useful when staging language-dependent UI transactionally. */
l10n_result_t l10n_lookup_key_for_language(l10n_language_t language,
                                           l10n_key_t key);

/* Maps stable sector IDs 0-4 to their shared localized display-name keys. */
l10n_key_t l10n_sector_name_key(unsigned int sector_id);

/* Registered key names have static lifetime; invalid identifiers return NULL. */
const char *l10n_key_name(l10n_key_t key);

/* Text is borrowed and valid until shutdown; failure placeholders have static
 * lifetime. Both lookups use the same fallback and diagnostics, without I/O
 * or allocation. String keys also support future data-owned references. */
l10n_result_t l10n_lookup_key(l10n_key_t key);
l10n_result_t l10n_lookup(const char *key);

/* Strictly validates the registry, both files and their parity using the
 * production parser. Neither paths nor the diagnostic stream are retained. */
bool l10n_validate_files(const char *english_path, const char *spanish_path,
                         FILE *diagnostics);

#endif
