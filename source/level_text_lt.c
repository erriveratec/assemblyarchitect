#include "level_text_lt.h"

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "utf8_u8.h"

enum {
	LT_LINE_CAPACITY = 1024,
	LT_VALUE_CAPACITY = 512
};

typedef struct lt_owned_text_t {
	char *hover_message;
	char *challenge;
} lt_owned_text_t;

typedef struct lt_repository_t {
	lt_owned_text_t entries[2][LT_IMPLEMENTED_LEVEL_COUNT];
	bool initialized;
} lt_repository_t;

static lt_repository_t g_repository;

#ifdef LEVEL_TEXT_TESTING
static size_t g_allocations_before_failure = SIZE_MAX;

void lt_fail_allocation_after_for_testing(size_t successful_allocations)
{
	g_allocations_before_failure = successful_allocations;
}
#endif

static void *lt_allocate(size_t size)
{
#ifdef LEVEL_TEXT_TESTING
	if (g_allocations_before_failure == 0) return NULL;
	if (g_allocations_before_failure != SIZE_MAX) {
		g_allocations_before_failure--;
	}
#endif
	return malloc(size);
}

static char *lt_trim(char *text)
{
	while (*text == ' ' || *text == '\t') text++;
	size_t length = strlen(text);
	while (length > 0 &&
	       (text[length - 1] == ' ' || text[length - 1] == '\t')) {
		text[--length] = '\0';
	}
	return text;
}

static bool lt_set_error(FILE *diagnostics, const char *path, size_t line,
                         int level_id, const char *property,
                         const char *message)
{
	if (diagnostics != NULL) {
		fprintf(diagnostics,
		        "level text: %s:%zu: level %d property '%s': %s\n",
		        path != NULL ? path : "<stream>", line, level_id,
		        property != NULL ? property : "section",
		        message != NULL ? message : "invalid data");
	}
	return false;
}

static bool lt_valid_text(const char *text, size_t length)
{
	if (length == 0 || length >= LT_VALUE_CAPACITY ||
	    !u8_is_valid(text, length)) {
		return false;
	}
	for (size_t index = 0; index < length; index++) {
		unsigned char character = (unsigned char)text[index];
		if (character < 0x20 || character == 0x7f) return false;
	}
	return true;
}

static char *lt_copy_text(const char *text, size_t length)
{
	char *copy = lt_allocate(length + 1);
	if (copy == NULL) return NULL;
	memcpy(copy, text, length);
	copy[length] = '\0';
	return copy;
}

static void lt_destroy_repository(lt_repository_t *repository)
{
	if (repository == NULL) return;
	for (size_t language = 0; language < 2; language++) {
		for (size_t level = 0; level < LT_IMPLEMENTED_LEVEL_COUNT; level++) {
			free(repository->entries[language][level].hover_message);
			free(repository->entries[language][level].challenge);
		}
	}
	memset(repository, 0, sizeof(*repository));
}

static bool lt_read_line(FILE *stream, char *line, size_t capacity,
                         size_t *length, bool *has_line)
{
	*length = 0;
	*has_line = false;
	for (;;) {
		int character = fgetc(stream);
		if (character == EOF) {
			if (ferror(stream)) return false;
			if (!*has_line) return true;
			break;
		}
		*has_line = true;
		if (character == '\0') return false;
		if (character == '\n') break;
		if (*length + 1 >= capacity) return false;
		line[(*length)++] = (char)character;
	}
	if (*length > 0 && line[*length - 1] == '\r') (*length)--;
	line[*length] = '\0';
	return true;
}

static bool lt_parse_level_header(const char *text, int *level_id)
{
	static const char prefix[] = "[level ";
	if (strncmp(text, prefix, sizeof(prefix) - 1) != 0) return false;
	const char *digits = text + sizeof(prefix) - 1;
	if (*digits < '0' || *digits > '9') return false;
	char *end = NULL;
	long parsed = strtol(digits, &end, 10);
	if (end == digits || end == NULL || strcmp(end, "]") != 0 ||
	    parsed < 0 || parsed > INT32_MAX) {
		return false;
	}
	*level_id = (int)parsed;
	return true;
}

static bool lt_parse_file(const char *path, size_t language_index,
                          lt_repository_t *repository, FILE *diagnostics)
{
	FILE *stream = fopen(path, "rb");
	if (stream == NULL) {
		return lt_set_error(diagnostics, path, 0, -1, "file",
		                    "could not open required locale file");
	}

	char line[LT_LINE_CAPACITY];
	size_t line_number = 0;
	int current_level = -1;
	int next_level = 0;
	bool valid = true;
	for (;;) {
		size_t length = 0;
		bool has_line = false;
		if (!lt_read_line(stream, line, sizeof(line), &length, &has_line)) {
			valid = lt_set_error(diagnostics, path, line_number + 1,
			                     current_level, "line",
			                     "read error, NUL byte, or line exceeds parser limit");
			break;
		}
		if (!has_line) break;
		line_number++;
		if (!u8_is_valid(line, length)) {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     "line", "invalid UTF-8");
			break;
		}
		char *text = lt_trim(line);
		if (*text == '\0' || *text == '#') continue;
		if (*text == '[') {
			int level_id = -1;
			if (!lt_parse_level_header(text, &level_id)) {
				valid = lt_set_error(diagnostics, path, line_number,
				                     current_level, "section",
				                     "malformed level section");
				break;
			}
			if (level_id >= LT_IMPLEMENTED_LEVEL_COUNT) {
				valid = lt_set_error(diagnostics, path, line_number, level_id,
				                     "section", "unknown or unimplemented level");
				break;
			}
			if (level_id != next_level) {
				valid = lt_set_error(
					diagnostics, path, line_number, level_id, "section",
					level_id < next_level ? "duplicate level section" :
					                        "level sections must be complete and ordered");
				break;
			}
			current_level = level_id;
			next_level++;
			continue;
		}
		if (current_level < 0) {
			valid = lt_set_error(diagnostics, path, line_number, -1, "section",
			                     "property appears before a level section");
			break;
		}

		char *equals = strchr(text, '=');
		if (equals == NULL) {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     "property", "expected property = value");
			break;
		}
		*equals = '\0';
		char *property = lt_trim(text);
		char *value = lt_trim(equals + 1);
		size_t value_length = strlen(value);
		if (!lt_valid_text(value, value_length)) {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     property, "empty, invalid, or overlong UTF-8 value");
			break;
		}

		char **destination = NULL;
		lt_owned_text_t *entry =
			&repository->entries[language_index][(size_t)current_level];
		if (strcmp(property, "hover_message") == 0) {
			destination = &entry->hover_message;
		} else if (strcmp(property, "challenge") == 0) {
			destination = &entry->challenge;
		} else {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     property, "unsupported property");
			break;
		}
		if (*destination != NULL) {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     property, "duplicate property");
			break;
		}
		*destination = lt_copy_text(value, value_length);
		if (*destination == NULL) {
			valid = lt_set_error(diagnostics, path, line_number, current_level,
			                     property, "allocation failed");
			break;
		}
	}

	if (valid && fclose(stream) != 0) {
		valid = lt_set_error(diagnostics, path, line_number, current_level,
		                     "file", "read or close failed");
		stream = NULL;
	} else if (stream != NULL) {
		fclose(stream);
		stream = NULL;
	}
	if (!valid) return false;
	if (next_level != LT_IMPLEMENTED_LEVEL_COUNT) {
		return lt_set_error(diagnostics, path, line_number,
		                    next_level, "section",
		                    "missing implemented level section");
	}
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		const lt_owned_text_t *entry =
			&repository->entries[language_index][(size_t)level_id];
		if (entry->hover_message == NULL) {
			return lt_set_error(diagnostics, path, line_number, level_id,
			                    "hover_message", "required property is missing");
		}
		if (entry->challenge == NULL) {
			return lt_set_error(diagnostics, path, line_number, level_id,
			                    "challenge", "required property is missing");
		}
	}
	return true;
}

static bool lt_has_word(const char *text, const char *word)
{
	size_t word_length = strlen(word);
	for (size_t offset = 0; text[offset] != '\0'; offset++) {
		if (strncmp(text + offset, word, word_length) != 0) continue;
		bool left_boundary = offset == 0 ||
			!isalnum((unsigned char)text[offset - 1]);
		bool right_boundary = !isalnum((unsigned char)text[offset + word_length]);
		if (left_boundary && right_boundary) return true;
	}
	return false;
}

static bool lt_validate_semantics(const lt_repository_t *repository,
                                  FILE *diagnostics)
{
	static const char *const required_challenge_tokens[] = {
		"Input Buffer [ib]", "Output Buffer [ob]"
	};
	static const char *const spanish_english_terms[] = {
		"Register", "REGISTER", "register", "Operand", "OPERAND", "operand",
		"Buffers", "BUFFERS", "buffers",
		"Instruction", "INSTRUCTION", "instruction", "Instructions",
		"INSTRUCTIONS", "instructions", "Value", "VALUE", "value", "Values",
		"VALUES", "values"
	};
	const lt_owned_text_t *english = repository->entries[0];
	const lt_owned_text_t *spanish = repository->entries[1];
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		for (size_t index = 0;
		     index < sizeof(required_challenge_tokens) /
		                 sizeof(required_challenge_tokens[0]);
		     index++) {
			const char *token = required_challenge_tokens[index];
			if (strstr(english[level_id].challenge, token) == NULL ||
			    strstr(spanish[level_id].challenge, token) == NULL) {
				return lt_set_error(
					diagnostics, "locale parity", 0, level_id, "challenge",
					"required fixed architecture name or operand is missing");
			}
		}
		for (size_t index = 0;
		     index < sizeof(spanish_english_terms) /
		                 sizeof(spanish_english_terms[0]);
		     index++) {
			if (lt_has_word(spanish[level_id].hover_message,
			                spanish_english_terms[index]) ||
			    lt_has_word(spanish[level_id].challenge,
			                spanish_english_terms[index])) {
				return lt_set_error(
					diagnostics, "es locale", 0, level_id, "text",
					"natural-language architecture terminology must be translated");
			}
		}
	}
	if (strstr(spanish[6].hover_message, "REGISTRO") == NULL) {
		return lt_set_error(diagnostics, "es locale", 0, 6, "hover_message",
		                    "register terminology must be translated as Registro");
	}

	static const struct {
		int level_id;
		const char *english_token;
		const char *spanish_token;
	} numeric_contracts[] = {
		{1, "maximum 2 instructions", "máximo de 2 instrucciones"},
		{2, "three times", "3 veces"}, {4, "C, B, A", "C, B, A"},
		{5, "A + B", "A + B"}, {6, "by 2", "por 2"}, {7, "by 4", "por 4"},
		{8, "maximum 3 instructions", "máximo de 3 instrucciones"},
		{9, "A+B, C+D, E+F", "A + B, C + D, E + F"},
		{9, "4 instructions", "4 instrucciones"},
		{10, "Add 5", "Suma 5"}, {10, "5 instructions", "5 instrucciones"},
		{11, "A + B, 0, C + D, 0, ...", "A + B, 0, C + D, 0, ..."},
		{12, "A + 10, B + 9, C + 8, D + 7, ...",
		     "A + 10, B + 9, C + 8, D + 7, ..."},
		{13, "first 0", "primer 0"}, {14, "7", "7"}, {14, "0", "0"},
		{15, "3", "3"}, {15, "0", "0"}
	};
	for (size_t index = 0;
	     index < sizeof(numeric_contracts) / sizeof(numeric_contracts[0]);
	     index++) {
		int level_id = numeric_contracts[index].level_id;
		if (strstr(english[level_id].challenge,
		           numeric_contracts[index].english_token) == NULL ||
		    strstr(spanish[level_id].challenge,
		           numeric_contracts[index].spanish_token) == NULL) {
			return lt_set_error(diagnostics, "locale parity", 0, level_id,
			                    "challenge",
			                    "educational value or sequence differs by locale");
		}
	}
	return true;
}

static bool lt_load_pair(const char *english_path, const char *spanish_path,
                         lt_repository_t *repository, FILE *diagnostics)
{
	if (english_path == NULL || spanish_path == NULL || repository == NULL) {
		return lt_set_error(diagnostics, "level text", 0, -1, "arguments",
		                    "both locale paths and a repository are required");
	}
	memset(repository, 0, sizeof(*repository));
	bool valid = lt_parse_file(english_path, 0, repository, diagnostics) &&
	             lt_parse_file(spanish_path, 1, repository, diagnostics) &&
	             lt_validate_semantics(repository, diagnostics);
	if (!valid) lt_destroy_repository(repository);
	else repository->initialized = true;
	return valid;
}

bool lt_init(const char *english_path, const char *spanish_path)
{
	if (g_repository.initialized) {
		fprintf(stderr, "level text: repository is already initialized\n");
		return false;
	}
	lt_repository_t candidate = {0};
	if (!lt_load_pair(english_path, spanish_path, &candidate, stderr)) {
		return false;
	}
	g_repository = candidate;
	return true;
}

void lt_shutdown(void)
{
	lt_destroy_repository(&g_repository);
}

bool lt_get(int level_id, l10n_language_t language, lt_level_text_t *text)
{
	if (text == NULL || !g_repository.initialized || level_id < 0 ||
	    level_id >= LT_IMPLEMENTED_LEVEL_COUNT ||
	    (language != L10N_ENGLISH && language != L10N_SPANISH)) {
		return false;
	}
	const lt_owned_text_t *entry =
		&g_repository.entries[(size_t)language][(size_t)level_id];
	*text = (lt_level_text_t){
		.hover_message = entry->hover_message,
		.challenge = entry->challenge
	};
	return true;
}

bool lt_validate_files(const char *english_path, const char *spanish_path,
                       FILE *diagnostics)
{
	lt_repository_t candidate = {0};
	bool valid = lt_load_pair(english_path, spanish_path, &candidate,
	                          diagnostics);
	lt_destroy_repository(&candidate);
	return valid;
}
