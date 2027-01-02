#include "localization_l10n.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "utf8_u8.h"

enum {
	L10N_KEY_MAX = 128,
	L10N_VALUE_MAX = 8192,
	L10N_LINE_MAX = L10N_KEY_MAX + L10N_VALUE_MAX + 32,
	L10N_DIAGNOSTIC_MAX = 128
};

static const char *const l10n_keys[] = {
	[L10N_KEY_LANGUAGE_ENGLISH] = "language.english",
	[L10N_KEY_LANGUAGE_SPANISH] = "language.spanish",
	[L10N_KEY_MENU_ESCAPE_FULLSCREEN] = "menu.escape.fullscreen",
	[L10N_KEY_MENU_ESCAPE_HEADING] = "menu.escape.heading",
	[L10N_KEY_MENU_ESCAPE_LANGUAGE] = "menu.escape.language",
	[L10N_KEY_MENU_ESCAPE_QUIT] = "menu.escape.quit",
	[L10N_KEY_MENU_ESCAPE_RESUME] = "menu.escape.resume",
	[L10N_KEY_MENU_ESCAPE_WINDOWED] = "menu.escape.windowed",
	[L10N_KEY_MENU_LANGUAGE_HEADING] = "menu.language.heading",
	[L10N_KEY_MENU_ESCAPE_SETTINGS] = "menu.escape.settings",
	[L10N_KEY_MENU_SETTINGS_HEADING] = "menu.settings.heading",
	[L10N_KEY_MENU_SETTINGS_TUTORIALS_ON] = "menu.settings.tutorials_on",
	[L10N_KEY_MENU_SETTINGS_TUTORIALS_OFF] = "menu.settings.tutorials_off",
	[L10N_KEY_MESSAGE_READY] = "message.ready",
	[L10N_KEY_MESSAGE_CLICK_ANYWHERE] = "message.click_anywhere",
	[L10N_KEY_MESSAGE_CLICK_TO_CONTINUE] = "message.click_to_continue",
	[L10N_KEY_DIALOG_SYSTEM_MESSAGE_HEADING] =
		"dialog.system_message.heading",
	[L10N_KEY_DIALOG_SYSTEM_NOTICE_HEADING] =
		"dialog.system_notice.heading",
	[L10N_KEY_DIALOG_SYSTEM_WARNING_HEADING] =
		"dialog.system_warning.heading",
	[L10N_KEY_DIALOG_INSTRUCTION_HEADING] = "dialog.instruction.heading",
	[L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING] =
		"dialog.instruction_feedback.heading",
	[L10N_KEY_NAVIGATION_BACK] = "navigation.back",
	[L10N_KEY_NAVIGATION_CONTINUE] = "navigation.continue",
	[L10N_KEY_SCREEN_TITLE_PROMPT] = "screen.title.prompt",
	[L10N_KEY_SCREEN_PLAYER_HEADING] = "screen.player.heading",
	[L10N_KEY_SCREEN_PLAYER_LORE_EXECUTOR] = "screen.player.lore.executor",
	[L10N_KEY_SCREEN_PLAYER_LORE_OPERATIVE] = "screen.player.lore.operative",
	[L10N_KEY_SCREEN_PLAYER_LORE_HANDLER] = "screen.player.lore.handler",
	[L10N_KEY_SCREEN_SECTOR_HEADING] = "screen.sector.heading",
	[L10N_KEY_SCREEN_SECTOR_LABEL] = "screen.sector.label",
	[L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE] = "screen.sector.name.architecture",
	[L10N_KEY_SCREEN_SECTOR_NAME_JUMP_FLOW] = "screen.sector.name.jump_flow",
	[L10N_KEY_SCREEN_SECTOR_NAME_COMPUTATION] = "screen.sector.name.computation",
	[L10N_KEY_SCREEN_SECTOR_NAME_BRANCHING] = "screen.sector.name.branching",
	[L10N_KEY_SCREEN_SECTOR_NAME_ADVANCED] = "screen.sector.name.advanced",
	[L10N_KEY_SCREEN_LEVEL_HEADING] = "screen.level.heading",
	[L10N_KEY_STAGE_BUTTON_RESET] = "stage_button.reset",
	[L10N_KEY_DIALOG_RESET_HEADING] = "dialog.reset.heading",
	[L10N_KEY_DIALOG_RESET_QUESTION] = "dialog.reset.question",
	[L10N_KEY_TUTORIAL_REVIEW_SHOW] = "tutorial_review.show",
	[L10N_KEY_TUTORIAL_REVIEW_PREVIOUS] = "tutorial_review.previous",
	[L10N_KEY_TUTORIAL_REVIEW_NEXT] = "tutorial_review.next",
	[L10N_KEY_TUTORIAL_REVIEW_CLOSE] = "tutorial_review.close",
	[L10N_KEY_COMMON_NO] = "common.no",
	[L10N_KEY_COMMON_YES] = "common.yes",
	[L10N_KEY_RESULT_ACTION_INSPECT] = "result.action.inspect",
	[L10N_KEY_RESULT_HEADING_COMPLETED] = "result.heading.completed",
	[L10N_KEY_RESULT_HEADING_FAILED] = "result.heading.failed",
	[L10N_KEY_RESULT_HEADING_INCONCLUSIVE] = "result.heading.inconclusive",
	[L10N_KEY_RESULT_MESSAGE_SUCCESS] = "result.message.success",
	[L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY] =
		"result.message.input_buffer_empty",
	[L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED] =
		"result.message.register_uninitialized",
	[L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED] =
		"result.message.flag_uninitialized",
	[L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT] =
		"result.message.output_value_incorrect",
	[L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED] =
		"result.message.input_values_unprocessed",
	[L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED] =
		"result.message.code_limit_exceeded",
	[L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE] =
		"result.message.output_buffer_incomplete",
	[L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED] =
		"result.message.validation_failed",
	[L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE] =
		"result.message.validation_unavailable",
	[L10N_KEY_PANEL_REGISTERS_HEADING] = "panel.registers.heading",
	[L10N_KEY_PANEL_IMMEDIATES_HEADING] = "panel.immediates.heading",
	[L10N_KEY_PANEL_INSTRUCTIONS_HEADING] = "panel.instructions.heading"
};

_Static_assert(sizeof(l10n_keys) / sizeof(l10n_keys[0]) == L10N_KEY_COUNT,
               "localization registry and enum counts differ");

static const l10n_key_t l10n_sector_name_keys[] = {
	L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE,
	L10N_KEY_SCREEN_SECTOR_NAME_JUMP_FLOW,
	L10N_KEY_SCREEN_SECTOR_NAME_COMPUTATION,
	L10N_KEY_SCREEN_SECTOR_NAME_BRANCHING,
	L10N_KEY_SCREEN_SECTOR_NAME_ADVANCED
};

typedef struct l10n_entry_t {
	char *key;
	char *value;
} l10n_entry_t;

typedef struct l10n_catalog_t {
	l10n_entry_t *entries;
	size_t count;
	size_t capacity;
} l10n_catalog_t;

typedef struct l10n_diagnostic_t {
	l10n_language_t language;
	l10n_status_t category;
	char key[L10N_KEY_MAX + 1];
} l10n_diagnostic_t;

static struct {
	l10n_catalog_t english;
	l10n_catalog_t spanish;
	bool initialized;
	bool spanish_available;
	l10n_language_t language;
	uint64_t revision;
	l10n_diagnostic_t diagnostics[L10N_DIAGNOSTIC_MAX];
	size_t diagnostic_count;
	bool diagnostics_full;
} l10n_state;

static void l10n_destroy_catalog(l10n_catalog_t *catalog)
{
	for (size_t i = 0; i < catalog->count; i++) {
		free(catalog->entries[i].key);
		free(catalog->entries[i].value);
	}
	free(catalog->entries);
	memset(catalog, 0, sizeof(*catalog));
}

static bool l10n_valid_utf8(const unsigned char *text, size_t length)
{
	if (!u8_is_valid((const char *)text, length)) {
		return false;
	}
	for (size_t i = 0; i < length; i++) {
		unsigned char c = text[i];
		if ((c < 0x20 && c != '\t') || c == 0x7f) {
			return false;
		}
	}
	return true;
}

static char *l10n_trim(char *text)
{
	while (*text == ' ' || *text == '\t') text++;
	size_t length = strlen(text);
	while (length && (text[length - 1] == ' ' || text[length - 1] == '\t')) {
		text[--length] = '\0';
	}
	return text;
}

static bool l10n_valid_key(const char *key)
{
	size_t length = strlen(key);
	if (length == 0 || length > L10N_KEY_MAX) return false;
	bool segment_start = true;
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)key[i];
		if (c == '.') {
			if (segment_start) return false;
			segment_start = true;
		} else if ((c >= 'a' && c <= 'z') ||
		           (!segment_start && ((c >= '0' && c <= '9') || c == '_'))) {
			segment_start = false;
		} else return false;
	}
	return !segment_start;
}

static int l10n_compare_entry(const void *left, const void *right)
{
	const l10n_entry_t *a = left;
	const l10n_entry_t *b = right;
	return strcmp(a->key, b->key);
}

static const char *l10n_find(const l10n_catalog_t *catalog, const char *key)
{
	size_t low = 0, high = catalog->count;
	while (low < high) {
		size_t mid = low + (high - low) / 2;
		int order = strcmp(key, catalog->entries[mid].key);
		if (order == 0) return catalog->entries[mid].value;
		if (order < 0) high = mid;
		else low = mid + 1;
	}
	return NULL;
}

static bool l10n_append(l10n_catalog_t *catalog, const char *key, const char *value)
{
	if (catalog->count == catalog->capacity) {
		size_t capacity = catalog->capacity ? catalog->capacity : 16;
		if (catalog->capacity) {
			if (capacity > SIZE_MAX / 2) return false;
			capacity *= 2;
		}
		if (capacity > SIZE_MAX / sizeof(*catalog->entries)) return false;
		l10n_entry_t *entries = realloc(catalog->entries, capacity * sizeof(*entries));
		if (entries == NULL) return false;
		catalog->entries = entries;
		catalog->capacity = capacity;
	}
	size_t key_size = strlen(key) + 1, value_size = strlen(value) + 1;
	char *owned_key = malloc(key_size);
	char *owned_value = malloc(value_size);
	if (owned_key == NULL || owned_value == NULL) {
		free(owned_key);
		free(owned_value);
		return false;
	}
	memcpy(owned_key, key, key_size);
	memcpy(owned_value, value, value_size);
	catalog->entries[catalog->count++] = (l10n_entry_t){owned_key, owned_value};
	return true;
}

static bool l10n_parse_line(char *line, size_t length, const char *path,
                            size_t number, l10n_catalog_t *catalog, FILE *diagnostics)
{
	if (!l10n_valid_utf8((const unsigned char *)line, length)) {
		fprintf(diagnostics, "localization: %s:%zu: invalid UTF-8 or control character\n", path, number);
		return false;
	}
	char *entry = l10n_trim(line);
	if (!*entry || *entry == '#') return true;
	char *delimiter = strchr(entry, '=');
	if (delimiter == NULL) {
		fprintf(diagnostics, "localization: %s:%zu: expected key = value\n", path, number);
		return false;
	}
	*delimiter = '\0';
	char *key = l10n_trim(entry);
	char *value = l10n_trim(delimiter + 1);
	if (!l10n_valid_key(key) || !*value || strlen(value) > L10N_VALUE_MAX ||
	    strchr(value, '\\') != NULL) {
		fprintf(diagnostics, "localization: %s:%zu: invalid key or value\n", path, number);
		return false;
	}
	if (!l10n_append(catalog, key, value)) {
		fprintf(diagnostics, "localization: %s:%zu: allocation failed or catalog too large\n", path, number);
		return false;
	}
	return true;
}

static bool l10n_load(const char *path, l10n_catalog_t *catalog, FILE *diagnostics)
{
	if (path == NULL || *path == '\0') {
		fprintf(diagnostics, "localization: invalid catalog path\n");
		return false;
	}
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		fprintf(diagnostics, "localization: %s: %s\n", path, strerror(errno));
		return false;
	}
	char line[L10N_LINE_MAX + 1];
	size_t length = 0, number = 1;
	bool valid = true;
	int c;
	while ((c = fgetc(file)) != EOF) {
		if (c == '\0' || (c != '\n' && length == L10N_LINE_MAX)) {
			fprintf(diagnostics, "localization: %s:%zu: NUL or line too long\n", path, number);
			valid = false;
			break;
		}
		if (c != '\n') {
			line[length++] = (char)c;
			continue;
		}
		line[length] = '\0';
		if (length && line[length - 1] == '\r') line[--length] = '\0';
		if (!l10n_parse_line(line, length, path, number, catalog, diagnostics)) {
			valid = false;
			break;
		}
		length = 0;
		number++;
	}
	if (valid && ferror(file)) {
		fprintf(diagnostics, "localization: %s:%zu: read error\n", path, number);
		valid = false;
	}
	if (valid && length) {
		line[length] = '\0';
		valid = l10n_parse_line(line, length, path, number, catalog, diagnostics);
	}
	if (fclose(file) != 0) {
		fprintf(diagnostics, "localization: %s: close failed\n", path);
		valid = false;
	}
	if (valid && catalog->count == 0) {
		fprintf(diagnostics, "localization: %s: empty catalog\n", path);
		valid = false;
	}
	if (valid) {
		qsort(catalog->entries, catalog->count, sizeof(*catalog->entries), l10n_compare_entry);
		for (size_t i = 1; i < catalog->count; i++) {
			if (strcmp(catalog->entries[i - 1].key, catalog->entries[i].key) == 0) {
				fprintf(diagnostics, "localization: %s: duplicate key '%s'\n", path, catalog->entries[i].key);
				valid = false;
				break;
			}
		}
	}
	if (!valid) l10n_destroy_catalog(catalog);
	return valid;
}

static bool l10n_parity(const l10n_catalog_t *english, const l10n_catalog_t *spanish,
                        FILE *diagnostics)
{
	size_t en = 0, es = 0;
	bool valid = true;
	while (en < english->count || es < spanish->count) {
		int order = en == english->count ? 1 : es == spanish->count ? -1 :
			strcmp(english->entries[en].key, spanish->entries[es].key);
		if (order < 0) {
			fprintf(diagnostics, "localization: es missing key '%s'\n", english->entries[en++].key);
			valid = false;
		} else if (order > 0) {
			fprintf(diagnostics, "localization: en missing key '%s' present in es\n", spanish->entries[es++].key);
			valid = false;
		} else {
			en++;
			es++;
		}
	}
	return valid;
}

static bool l10n_validate_registry(const char *const *keys, size_t count, FILE *diagnostics)
{
	bool valid = true;
	if (count != L10N_KEY_COUNT) {
		fprintf(diagnostics, "localization: registry count %zu differs from enum count %d\n",
		        count, L10N_KEY_COUNT);
		valid = false;
	}
	for (size_t i = 0; i < count; i++) {
		if (keys[i] == NULL || !l10n_valid_key(keys[i])) {
			fprintf(diagnostics, "localization: invalid registered key at index %zu\n", i);
			valid = false;
			continue;
		}
		for (size_t j = 0; j < i; j++) {
			if (keys[j] != NULL && strcmp(keys[i], keys[j]) == 0) {
				fprintf(diagnostics, "localization: duplicate registered key '%s' at indexes %zu and %zu\n",
				        keys[i], j, i);
				valid = false;
			}
		}
	}
	return valid;
}

static bool l10n_validate_required_keys(const l10n_catalog_t *catalog, const char *language,
                                        FILE *diagnostics)
{
	bool valid = true;
	for (size_t i = 0; i < L10N_KEY_COUNT; i++) {
		if (l10n_find(catalog, l10n_keys[i]) == NULL) {
			fprintf(diagnostics, "localization: %s missing registered key '%s'\n",
			        language, l10n_keys[i]);
			valid = false;
		}
	}
	return valid;
}

static bool l10n_validate_catalog(const l10n_catalog_t *catalog, const char *language,
                                  FILE *diagnostics)
{
	bool valid = l10n_validate_required_keys(catalog, language, diagnostics);
	for (size_t i = 0; i < catalog->count; i++) {
		bool registered = false;
		for (size_t j = 0; j < L10N_KEY_COUNT; j++) {
			if (strcmp(catalog->entries[i].key, l10n_keys[j]) == 0) {
				registered = true;
				break;
			}
		}
		if (!registered) {
			fprintf(diagnostics, "localization: %s unknown key '%s'\n",
			        language, catalog->entries[i].key);
			valid = false;
		}
	}
	return valid;
}

bool l10n_validate_files(const char *english_path, const char *spanish_path, FILE *diagnostics)
{
	if (diagnostics == NULL) return false;
	l10n_catalog_t english = {0}, spanish = {0};
	bool registry_ok = l10n_validate_registry(l10n_keys,
	                                          sizeof(l10n_keys) / sizeof(l10n_keys[0]),
	                                          diagnostics);
	bool en_ok = l10n_load(english_path, &english, diagnostics);
	bool es_ok = l10n_load(spanish_path, &spanish, diagnostics);
	if (!en_ok) fprintf(diagnostics, "localization: en catalog load or parse failed\n");
	if (!es_ok) fprintf(diagnostics, "localization: es catalog load or parse failed\n");
	bool result = registry_ok && en_ok && es_ok;
	if (registry_ok && en_ok && !l10n_validate_catalog(&english, "en", diagnostics)) result = false;
	if (registry_ok && es_ok && !l10n_validate_catalog(&spanish, "es", diagnostics)) result = false;
	if (en_ok && es_ok && !l10n_parity(&english, &spanish, diagnostics)) result = false;
	l10n_destroy_catalog(&english);
	l10n_destroy_catalog(&spanish);
	return result;
}

l10n_status_t l10n_init(const char *english_path, const char *spanish_path)
{
	if (l10n_state.initialized) return L10N_ALREADY_INITIALIZED;
	l10n_catalog_t english = {0}, spanish = {0};
	if (!l10n_load(english_path, &english, stderr)) {
		l10n_shutdown();
		return L10N_ERROR;
	}
	if (!l10n_validate_required_keys(&english, "en", stderr)) {
		l10n_destroy_catalog(&english);
		l10n_shutdown();
		return L10N_ERROR;
	}
	bool spanish_ok = l10n_load(spanish_path, &spanish, stderr);
	l10n_state.english = english;
	l10n_state.spanish = spanish;
	l10n_state.spanish_available = spanish_ok;
	l10n_state.language = L10N_ENGLISH;
	l10n_state.revision = 1;
	l10n_state.initialized = true;
	return L10N_OK;
}

void l10n_shutdown(void)
{
	l10n_destroy_catalog(&l10n_state.english);
	l10n_destroy_catalog(&l10n_state.spanish);
	memset(&l10n_state, 0, sizeof(l10n_state));
}

const char *l10n_language_code(l10n_language_t language)
{
	if (language == L10N_ENGLISH) return "en";
	if (language == L10N_SPANISH) return "es";
	return NULL;
}

bool l10n_language_from_code(const char *code, l10n_language_t *language)
{
	if (code == NULL || language == NULL) return false;
	if (strcmp(code, "en") == 0) *language = L10N_ENGLISH;
	else if (strcmp(code, "es") == 0) *language = L10N_SPANISH;
	else return false;
	return true;
}

l10n_language_t l10n_current_language(void)
{
	return l10n_state.language;
}

uint64_t l10n_revision(void)
{
	return l10n_state.revision;
}

l10n_status_t l10n_set_language(l10n_language_t language)
{
	if (!l10n_state.initialized) return L10N_NOT_INITIALIZED;
	if (l10n_language_code(language) == NULL) return L10N_INVALID_ARGUMENT;
	if (language == L10N_SPANISH && !l10n_state.spanish_available) return L10N_UNAVAILABLE;
	if (language == l10n_state.language) return L10N_OK;
	l10n_state.language = language;
	l10n_state.revision = l10n_state.revision == UINT64_MAX ?
		1 : l10n_state.revision + 1;
	return L10N_OK;
}

static void l10n_report_for_language(l10n_language_t language,
                                     l10n_status_t category,
                                     const char *key)
{
	const char *identity = key != NULL && strlen(key) <= L10N_KEY_MAX ? key : "<invalid>";
	for (size_t i = 0; i < l10n_state.diagnostic_count; i++) {
		l10n_diagnostic_t *item = &l10n_state.diagnostics[i];
		if (item->language == language && item->category == category &&
		    strcmp(item->key, identity) == 0) return;
	}
	if (l10n_state.diagnostic_count == L10N_DIAGNOSTIC_MAX) {
		if (!l10n_state.diagnostics_full) {
			fprintf(stderr, "localization: diagnostic limit reached; further unique warnings suppressed\n");
			l10n_state.diagnostics_full = true;
		}
		return;
	}
	l10n_diagnostic_t *item = &l10n_state.diagnostics[l10n_state.diagnostic_count++];
	item->language = language;
	item->category = category;
	memcpy(item->key, identity, strlen(identity) + 1);
	const char *message = category == L10N_FALLBACK ? "missing translation; using English" :
		category == L10N_MISSING ? "missing canonical English key" :
		category == L10N_INVALID_ARGUMENT ? "invalid lookup key" : "lookup before initialization";
	fprintf(stderr, "localization: %s: key '%s': %s\n",
	        l10n_language_code(language) != NULL ?
		        l10n_language_code(language) : "unknown",
	        identity, message);
}

static void l10n_report(l10n_status_t category, const char *key)
{
	l10n_report_for_language(l10n_state.language, category, key);
}

const char *l10n_key_name(l10n_key_t key)
{
	if ((unsigned)key >= L10N_KEY_COUNT) return NULL;
	return l10n_keys[(unsigned)key];
}

l10n_key_t l10n_sector_name_key(unsigned int sector_id)
{
	if (sector_id >= sizeof(l10n_sector_name_keys) /
	                 sizeof(l10n_sector_name_keys[0])) {
		return L10N_KEY_COUNT;
	}
	return l10n_sector_name_keys[sector_id];
}

static l10n_result_t l10n_lookup_for_language(const char *key,
                                              l10n_language_t language)
{
	if (!l10n_state.initialized) {
		l10n_report_for_language(language, L10N_NOT_INITIALIZED, key);
		return (l10n_result_t){L10N_NOT_INITIALIZED, "[localization unavailable]"};
	}
	if (key == NULL || !l10n_valid_key(key)) {
		l10n_report_for_language(language, L10N_INVALID_ARGUMENT, key);
		return (l10n_result_t){L10N_INVALID_ARGUMENT, "[invalid localization key]"};
	}
	const char *english = l10n_find(&l10n_state.english, key);
	if (english == NULL) {
		l10n_report_for_language(language, L10N_MISSING, key);
		return (l10n_result_t){L10N_MISSING, "[missing localization]"};
	}
	if (language == L10N_SPANISH) {
		const char *spanish = l10n_find(&l10n_state.spanish, key);
		if (spanish != NULL) return (l10n_result_t){L10N_OK, spanish};
		l10n_report_for_language(language, L10N_FALLBACK, key);
		return (l10n_result_t){L10N_FALLBACK, english};
	}
	return (l10n_result_t){L10N_OK, english};
}

l10n_result_t l10n_lookup_key_for_language(l10n_language_t language,
                                           l10n_key_t key)
{
	const char *name = l10n_key_name(key);
	if (name == NULL || l10n_language_code(language) == NULL) {
		l10n_report(L10N_INVALID_ARGUMENT, "<invalid typed key or language>");
		return (l10n_result_t){L10N_INVALID_ARGUMENT, "[invalid localization key]"};
	}
	if (language == L10N_SPANISH && !l10n_state.spanish_available) {
		return (l10n_result_t){L10N_UNAVAILABLE, "[localization unavailable]"};
	}
	return l10n_lookup_for_language(name, language);
}

l10n_result_t l10n_lookup_key(l10n_key_t key)
{
	return l10n_lookup_key_for_language(l10n_state.language, key);
}

l10n_result_t l10n_lookup(const char *key)
{
	return l10n_lookup_for_language(key, l10n_state.language);
}
