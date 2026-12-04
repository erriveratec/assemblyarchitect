#include "level_text_lt.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "utf8_u8.h"

enum {
	LT_LINE_CAPACITY = 8192,
	LT_VALUE_CAPACITY = 8192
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

static bool lt_valid_text(const char *text, size_t length, bool multiline)
{
	if (length == 0 || length >= LT_VALUE_CAPACITY ||
	    !u8_is_valid(text, length)) {
		return false;
	}
	for (size_t index = 0; index < length; index++) {
		unsigned char character = (unsigned char)text[index];
		if ((character < 0x20 &&
		     !(multiline && (character == '\n' || character == '\t'))) ||
		    character == 0x7f) {
			return false;
		}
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

static const char *lt_language_name(size_t language)
{
	return language == 0 ? "en" : "es";
}

static bool lt_store_value(char **destination, const char *text,
                           size_t length, const char *path, size_t line_number,
                           int level_id, const char *field, bool multiline,
                           FILE *diagnostics)
{
	if (*destination != NULL) {
		return lt_set_error(diagnostics, path, line_number, level_id, field,
		                    "duplicate language value");
	}
	if (!lt_valid_text(text, length, multiline)) {
		return lt_set_error(diagnostics, path, line_number, level_id, field,
		                    "empty, invalid, or overlong UTF-8 value");
	}
	*destination = lt_copy_text(text, length);
	if (*destination == NULL) {
		return lt_set_error(diagnostics, path, line_number, level_id, field,
		                    "allocation failed");
	}
	return true;
}

static bool lt_parse_level_file(const char *path, int level_id,
                                lt_owned_text_t entries[2],
                                FILE *diagnostics)
{
	FILE *stream = fopen(path, "rb");
	if (stream == NULL) {
		return lt_set_error(diagnostics, path, 0, level_id, "file",
		                    "could not open required level-local text file");
	}

	char line[LT_LINE_CAPACITY];
	char challenge[LT_VALUE_CAPACITY];
	size_t line_number = 0;
	size_t challenge_length = 0;
	size_t challenge_line_count = 0;
	size_t challenge_language = SIZE_MAX;
	bool reading_challenge = false;
	bool hover_section_seen = false;
	bool challenge_section_seen = false;
	bool valid = true;
	enum { LT_SECTION_NONE, LT_SECTION_HOVER, LT_SECTION_CHALLENGE } section =
	    LT_SECTION_NONE;
	for (;;) {
		size_t length = 0;
		bool has_line = false;
		if (!lt_read_line(stream, line, sizeof(line), &length, &has_line)) {
			valid = lt_set_error(diagnostics, path, line_number + 1, level_id,
			                     "line",
			                     "read error, NUL byte, or line exceeds parser limit");
			break;
		}
		if (!has_line) break;
		line_number++;
		if (!u8_is_valid(line, length)) {
			valid = lt_set_error(diagnostics, path, line_number, level_id,
			                     "text", "invalid UTF-8");
			break;
		}
		if (reading_challenge) {
			char marker[LT_LINE_CAPACITY];
			memcpy(marker, line, length + 1);
			char *delimiter = lt_trim(marker);
			char end_marker[16];
			snprintf(end_marker, sizeof(end_marker), "%s_end",
			         lt_language_name(challenge_language));
			if (strcmp(delimiter, end_marker) == 0) {
				char **destination = challenge_language == 0
				                         ? &entries[0].challenge
				                         : &entries[1].challenge;
				if (!lt_store_value(destination, challenge,
				                    challenge_length, path, line_number,
				                    level_id, "challenge", true,
				                    diagnostics)) {
					valid = false;
					break;
				}
				reading_challenge = false;
				challenge_language = SIZE_MAX;
				challenge_length = 0;
				challenge_line_count = 0;
				challenge[0] = '\0';
				continue;
			}
			if (challenge_line_count > 0) {
				if (challenge_length + 1 >= sizeof(challenge)) {
					valid = lt_set_error(diagnostics, path, line_number,
					                     level_id, "challenge",
					                     "value exceeds parser limit");
					break;
				}
				challenge[challenge_length++] = '\n';
			}
			if (length >= sizeof(challenge) - challenge_length) {
				valid = lt_set_error(diagnostics, path, line_number, level_id,
				                     "challenge",
				                     "value exceeds parser limit");
				break;
			}
			memcpy(challenge + challenge_length, line, length);
			challenge_length += length;
			challenge[challenge_length] = '\0';
			challenge_line_count++;
			continue;
		}

		char *text = lt_trim(line);
		if (*text == '\0' || *text == '#') continue;
		if (*text == '[') {
			if (strcmp(text, "[hover_message]") == 0) {
				if (hover_section_seen || challenge_section_seen) {
					valid = lt_set_error(diagnostics, path, line_number,
					                     level_id, "hover_message",
					                     "duplicate or out-of-order section");
					break;
				}
				hover_section_seen = true;
				section = LT_SECTION_HOVER;
			} else if (strcmp(text, "[challenge]") == 0) {
				if (!hover_section_seen || challenge_section_seen) {
					valid = lt_set_error(diagnostics, path, line_number,
					                     level_id, "challenge",
					                     "duplicate or out-of-order section");
					break;
				}
				challenge_section_seen = true;
				section = LT_SECTION_CHALLENGE;
			} else {
				valid = lt_set_error(diagnostics, path, line_number, level_id,
				                     "section", "unknown or malformed section");
				break;
			}
			continue;
		}
		if (section == LT_SECTION_CHALLENGE &&
		    (strcmp(text, "en_begin") == 0 ||
		     strcmp(text, "es_begin") == 0)) {
			challenge_language = text[0] == 'e' && text[1] == 'n' ? 0 : 1;
			char **destination = challenge_language == 0
			                         ? &entries[0].challenge
			                         : &entries[1].challenge;
			if (*destination != NULL) {
				valid = lt_set_error(diagnostics, path, line_number, level_id,
				                     "challenge", "duplicate language block");
				break;
			}
			reading_challenge = true;
			challenge_length = 0;
			challenge[0] = '\0';
			continue;
		}

		char *equals = strchr(text, '=');
		if (equals == NULL || section != LT_SECTION_HOVER) {
			valid = lt_set_error(diagnostics, path, line_number, level_id,
			                     section == LT_SECTION_CHALLENGE ? "challenge" :
			                                                       "hover_message",
			                     "expected a supported language value");
			break;
		}
		*equals = '\0';
		char *language = lt_trim(text);
		char *value = lt_trim(equals + 1);
		char **destination = NULL;
		if (strcmp(language, "en") == 0) {
			destination = &entries[0].hover_message;
		} else if (strcmp(language, "es") == 0) {
			destination = &entries[1].hover_message;
		} else {
			valid = lt_set_error(diagnostics, path, line_number, level_id,
			                     language, "unknown language identifier");
			break;
		}
		valid = lt_store_value(destination, value, strlen(value), path,
		                       line_number, level_id, "hover_message", false,
		                       diagnostics);
		if (!valid) break;
	}

	if (valid && reading_challenge) {
		valid = lt_set_error(diagnostics, path, line_number, level_id,
		                     "challenge", "missing language block end delimiter");
	}
	if (fclose(stream) != 0 && valid) {
		valid = lt_set_error(diagnostics, path, line_number, level_id, "file",
		                     "read or close failed");
	}
	if (!valid) return false;
	if (!hover_section_seen || !challenge_section_seen) {
		return lt_set_error(diagnostics, path, line_number, level_id, "section",
		                    "required section is missing");
	}
	for (size_t language = 0; language < 2; language++) {
		if (entries[language].hover_message == NULL) {
			return lt_set_error(diagnostics, path, line_number, level_id,
			                    "hover_message", "required language value is missing");
		}
		if (entries[language].challenge == NULL) {
			return lt_set_error(diagnostics, path, line_number, level_id,
			                    "challenge", "required language block is missing");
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

static bool lt_set_semantic_error(FILE *diagnostics, const char *levels_root,
                                  int level_id, const char *field,
                                  const char *message)
{
	char path[LT_LINE_CAPACITY];
	int length = snprintf(path, sizeof(path), "%s/%02d/text.cfg",
	                      levels_root, level_id);
	if (length < 0 || (size_t)length >= sizeof(path)) {
		return lt_set_error(diagnostics, levels_root, 0, level_id, field,
		                    message);
	}
	return lt_set_error(diagnostics, path, 0, level_id, field, message);
}

static bool lt_validate_semantics(const lt_repository_t *repository,
                                  const char *levels_root,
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
				return lt_set_semantic_error(
					diagnostics, levels_root, level_id, "challenge",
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
				return lt_set_semantic_error(
					diagnostics, levels_root, level_id, "text",
					"natural-language architecture terminology must be translated");
			}
		}
	}
	if (strstr(spanish[6].hover_message, "REGISTRO") == NULL) {
		return lt_set_semantic_error(
			diagnostics, levels_root, 6, "hover_message",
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
			return lt_set_semantic_error(
				diagnostics, levels_root, level_id, "challenge",
				"educational value or sequence differs by locale");
		}
	}
	return true;
}

static bool lt_check_extra_level_files(const char *levels_root,
                                       FILE *diagnostics)
{
	DIR *directory = opendir(levels_root);
	if (directory == NULL) {
		return lt_set_error(diagnostics, levels_root, 0, -1, "directory",
		                    "could not open level resource directory");
	}
	bool valid = true;
	struct dirent *entry = NULL;
	while ((entry = readdir(directory)) != NULL) {
		const char *name = entry->d_name;
		if (!isdigit((unsigned char)name[0])) continue;
		const char *digit = name;
		while (isdigit((unsigned char)*digit)) digit++;
		if (*digit != '\0') continue;
		errno = 0;
		char *end = NULL;
		long level_id = strtol(name, &end, 10);
		if (end == name || *end != '\0') {
			continue;
		}
		if (errno != 0) level_id = -1;
		char canonical_name[3];
		int canonical_length =
		    snprintf(canonical_name, sizeof(canonical_name), "%02ld", level_id);
		if (canonical_length == 2 &&
		    strcmp(name, canonical_name) == 0 &&
		    level_id >= 0 &&
		    level_id < LT_IMPLEMENTED_LEVEL_COUNT) {
			continue;
		}
		char path[LT_LINE_CAPACITY];
		int length = snprintf(path, sizeof(path), "%s/%s/text.cfg",
		                      levels_root, name);
		if (length < 0 || (size_t)length >= sizeof(path)) {
			valid = lt_set_error(diagnostics, levels_root, 0, -1, "directory",
			                     "level resource path exceeds parser limit");
			break;
		}
		struct stat status;
		if (stat(path, &status) == 0) {
			valid = lt_set_error(
				diagnostics, path, 0,
				level_id <= INT32_MAX ? (int)level_id : -1, "file",
				"text file exists outside the implemented level set");
			break;
		}
		if (errno != ENOENT && errno != ENOTDIR) {
			valid = lt_set_error(diagnostics, path, 0,
			                     level_id <= INT32_MAX ? (int)level_id : -1,
			                     "file", "could not inspect level text resource");
			break;
		}
	}
	if (closedir(directory) != 0 && valid) {
		valid = lt_set_error(diagnostics, levels_root, 0, -1, "directory",
		                     "directory read or close failed");
	}
	return valid;
}

static bool lt_load_directory(const char *levels_root,
                              lt_repository_t *repository,
                              FILE *diagnostics)
{
	if (levels_root == NULL || levels_root[0] == '\0' || repository == NULL) {
		return lt_set_error(diagnostics, "level text", 0, -1, "arguments",
		                    "a level resource directory and repository are required");
	}
	memset(repository, 0, sizeof(*repository));
	bool valid = lt_check_extra_level_files(levels_root, diagnostics);
	for (int level_id = 0;
	     valid && level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		char path[LT_LINE_CAPACITY];
		int length = snprintf(path, sizeof(path), "%s/%02d/text.cfg",
		                      levels_root, level_id);
		if (length < 0 || (size_t)length >= sizeof(path)) {
			valid = lt_set_error(diagnostics, levels_root, 0, level_id, "file",
			                     "level resource path exceeds parser limit");
			break;
		}
		lt_owned_text_t parsed[2] = {0};
		valid = lt_parse_level_file(path, level_id, parsed, diagnostics);
		if (valid) {
			repository->entries[0][level_id] = parsed[0];
			repository->entries[1][level_id] = parsed[1];
		} else {
			free(parsed[0].hover_message);
			free(parsed[0].challenge);
			free(parsed[1].hover_message);
			free(parsed[1].challenge);
		}
	}
	if (valid) {
		valid = lt_validate_semantics(repository, levels_root, diagnostics);
	}
	if (!valid) lt_destroy_repository(repository);
	else repository->initialized = true;
	return valid;
}

bool lt_init(const char *levels_root)
{
	if (g_repository.initialized) {
		fprintf(stderr, "level text: repository is already initialized\n");
		return false;
	}
	lt_repository_t candidate = {0};
	if (!lt_load_directory(levels_root, &candidate, stderr)) {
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

bool lt_validate_files(const char *levels_root, FILE *diagnostics)
{
	lt_repository_t candidate = {0};
	bool valid = lt_load_directory(levels_root, &candidate, diagnostics);
	lt_destroy_repository(&candidate);
	return valid;
}
