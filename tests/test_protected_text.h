#ifndef TEST_PROTECTED_TEXT_H
#define TEST_PROTECTED_TEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static const char *const TEST_PROTECTED_TEXT_TOKENS[] = {
	"MOV", "ADD", "SUB", "CMP", "JMP", "JE", "JNE",
	"rax", "rbx", "rcx", "rdx", "rsi", "rdi",
	"r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
	"[ib]", "[ob]",
	"ADDRESS 00", "ADDRESS 01", "ADDRESS 02", "ADDRESS 03",
	"ADDRESS 04", "ADDRESS 05", "ADDRESS 06", "ADDRESS 07",
	"ADDRESS 08", "ADDRESS 09", "ADDRESS 0A", "ADDRESS 0B",
	"ADDRESS 0C", "ADDRESS 0D", "ADDRESS 0E", "ADDRESS 0F",
	"ADDRESS 10",
	"@syntax ", "@directive ", "@warning "
};

static inline bool test_protected_text_identifier_character(char character)
{
	return (character >= 'A' && character <= 'Z') ||
	       (character >= 'a' && character <= 'z') ||
	       (character >= '0' && character <= '9') || character == '_';
}

static inline size_t test_count_protected_text_token(const char *text,
                                                     const char *token)
{
	size_t count = 0;
	size_t length = strlen(token);
	const char *found = text;
	while ((found = strstr(found, token)) != NULL) {
		bool left_boundary =
		    !test_protected_text_identifier_character(token[0]) ||
		    found == text ||
		    !test_protected_text_identifier_character(found[-1]);
		bool right_boundary =
		    !test_protected_text_identifier_character(token[length - 1]) ||
		    !test_protected_text_identifier_character(found[length]);
		if (left_boundary && right_boundary) count++;
		found += length;
	}
	return count;
}

static inline bool test_protected_text_tokens_match(const char *english,
                                                    const char *spanish)
{
	for (size_t index = 0;
	     index < sizeof(TEST_PROTECTED_TEXT_TOKENS) /
	                 sizeof(TEST_PROTECTED_TEXT_TOKENS[0]);
	     index++) {
		const char *token = TEST_PROTECTED_TEXT_TOKENS[index];
		if (test_count_protected_text_token(english, token) !=
		    test_count_protected_text_token(spanish, token)) {
			return false;
		}
	}
	return true;
}

static inline int test_next_protected_text_token(const char **cursor,
                                                 const char *start,
                                                 const char *end)
{
	for (const char *position = *cursor; position < end; position++) {
		for (size_t index = 0;
		     index < sizeof(TEST_PROTECTED_TEXT_TOKENS) /
		                 sizeof(TEST_PROTECTED_TEXT_TOKENS[0]);
		     index++) {
			const char *token = TEST_PROTECTED_TEXT_TOKENS[index];
			size_t length = strlen(token);
			if (length > (size_t)(end - position) ||
			    strncmp(position, token, length) != 0) {
				continue;
			}
			bool left_boundary =
			    !test_protected_text_identifier_character(token[0]) ||
			    position == start ||
			    !test_protected_text_identifier_character(position[-1]);
			bool right_boundary =
			    !test_protected_text_identifier_character(token[length - 1]) ||
			    position + length == end ||
			    !test_protected_text_identifier_character(position[length]);
			if (left_boundary && right_boundary) {
				*cursor = position + length;
				return (int)index;
			}
		}
	}
	*cursor = end;
	return -1;
}

static inline int test_next_tutorial_markup(const char **cursor,
                                             const char **content,
                                             const char **line_end)
{
	static const char *const prefixes[] = {
		"@syntax ", "@directive ", "@warning "
	};
	while (**cursor != '\0') {
		const char *line = *cursor;
		const char *end = strchr(line, '\n');
		if (end == NULL) end = line + strlen(line);
		*cursor = *end == '\n' ? end + 1 : end;
		while (line < end && (*line == ' ' || *line == '\t')) line++;
		for (size_t index = 0; index < sizeof(prefixes) / sizeof(prefixes[0]);
		     index++) {
			size_t length = strlen(prefixes[index]);
			if (length <= (size_t)(end - line) &&
			    strncmp(line, prefixes[index], length) == 0) {
				*content = line + length;
				*line_end = end;
				return (int)index + 1;
			}
		}
	}
	return 0;
}

static inline bool test_tutorial_markup_matches(const char *english,
                                                 const char *spanish)
{
	const char *english_cursor = english;
	const char *spanish_cursor = spanish;
	for (;;) {
		const char *english_content = NULL;
		const char *spanish_content = NULL;
		const char *english_end = NULL;
		const char *spanish_end = NULL;
		int english_kind = test_next_tutorial_markup(
		    &english_cursor, &english_content, &english_end);
		int spanish_kind = test_next_tutorial_markup(
		    &spanish_cursor, &spanish_content, &spanish_end);
		if (english_kind != spanish_kind) return false;
		if (english_kind == 0) return true;
		if (english_kind != 1) continue;

		const char *english_token = english_content;
		const char *spanish_token = spanish_content;
		for (;;) {
			int english_index = test_next_protected_text_token(
			    &english_token, english_content, english_end);
			int spanish_index = test_next_protected_text_token(
			    &spanish_token, spanish_content, spanish_end);
			if (english_index != spanish_index) return false;
			if (english_index < 0) break;
		}
	}
}

#endif
