#include "gameplay/operand_feedback_of.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "utf8_u8.h"

enum { OF_MAX_DEFINITIONS = 32, OF_LINE_CAPACITY = 512 };

struct of_repository_t {
	of_definition_t *definitions;
	size_t count;
	char fallback_name[64];
	bool has_format;
	bool has_fallback;
	bool has_defaults;
	bool has_cases;
};

typedef struct of_defaults_t {
	enum text_box_positions box;
	bool large_box;
	bool large_text;
	int header;
	of_dismiss_t dismiss;
} of_defaults_t;

static char *of_trim(char *text)
{
	while (*text == ' ' || *text == '\t') {
		text++;
	}
	size_t length = strlen(text);
	while (length > 0 &&
	       (text[length - 1] == ' ' || text[length - 1] == '\t')) {
		text[--length] = '\0';
	}
	return text;
}

static bool of_set_error(
	char *error, size_t error_size, const char *source,
	const char *section, const char *property, const char *message)
{
	if (error != NULL && error_size > 0) {
		snprintf(error, error_size, "%s: section '%s', property '%s': %s",
		         source != NULL ? source : "operand_feedback.cfg",
		         section != NULL ? section : "operand_feedback",
		         property != NULL ? property : "configuration", message);
	}
	return false;
}

static bool of_parse_box(const char *value, enum text_box_positions *box)
{
	if (strcmp(value, "center_up") == 0) *box = TX_CENTER_UP_BOX;
	else if (strcmp(value, "upper") == 0) *box = TX_UPPER_BOX;
	else if (strcmp(value, "upper_right") == 0) *box = TX_UPPER_RIGHT_BOX;
	else if (strcmp(value, "center") == 0) *box = TX_CENTER_BOX;
	else if (strcmp(value, "center_right") == 0) *box = TX_CENTER_RIGHT_BOX;
	else if (strcmp(value, "lower") == 0) *box = TX_LOWER_BOX;
	else if (strcmp(value, "code") == 0) *box = TX_CODE_BOX;
	else if (strcmp(value, "instruction") == 0) *box = TX_INS_BOX;
	else return false;
	return true;
}

static bool of_parse_header(const char *value, int *header)
{
	if (strcmp(value, "none") == 0) *header = TX_NONE;
	else if (strcmp(value, "system_message") == 0) *header = TX_SYSMES;
	else if (strcmp(value, "system_notice") == 0) *header = TX_SYSNOT;
	else if (strcmp(value, "system_warning") == 0) *header = TX_SYSWAR;
	else if (strcmp(value, "instruction") == 0) *header = TX_INS;
	else if (strcmp(value, "instruction_feedback") == 0) {
		*header = TX_INS_FEEDBACK;
	}
	else return false;
	return true;
}

static ce_operand_feedback_id_t of_parse_diagnostic(const char *value)
{
	if (strcmp(value, "MOV_OUTPUT_BUFFER_AS_SOURCE") == 0) {
		return CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE;
	}
	if (strcmp(value, "MOV_INPUT_BUFFER_AS_DESTINATION") == 0) {
		return CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION;
	}
	if (strcmp(value, "MOV_BUFFER_TO_BUFFER") == 0) {
		return CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER;
	}
	if (strcmp(value, "INCOMPATIBLE_OPERAND_GENERIC") == 0) {
		return CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC;
	}
	return CE_OPERAND_FEEDBACK_NONE;
}

static const of_definition_t *of_find_name(
	const of_repository_t *repository, const char *name)
{
	for (size_t index = 0; index < repository->count; index++) {
		if (strcmp(repository->definitions[index].name, name) == 0) {
			return &repository->definitions[index];
		}
	}
	return NULL;
}

static bool of_append_text(
	of_definition_t *definition, const char *line, size_t length,
	bool add_newline)
{
	size_t used = definition->text != NULL ? strlen(definition->text) : 0;
	if (length > 8192 || used > 8192 - length - (add_newline ? 1u : 0u)) {
		return false;
	}
	char *text = realloc(definition->text, used + length +
	                     (add_newline ? 2u : 1u));
	if (text == NULL) {
		return false;
	}
	definition->text = text;
	if (add_newline) text[used++] = '\n';
	memcpy(text + used, line, length);
	text[used + length] = '\0';
	return true;
}

static bool of_apply_property(
	const char *key, const char *value, of_definition_t *definition,
	of_defaults_t *defaults, bool is_defaults, bool *diagnostic_seen,
	char *error, size_t error_size, const char *source, const char *section)
{
	if (strcmp(key, "box") == 0) {
		enum text_box_positions box;
		if (!of_parse_box(value, &box)) {
			return of_set_error(error, error_size, source, section, key,
			                    "unsupported box value");
		}
		if (is_defaults) defaults->box = box;
		else definition->box = box;
	} else if (strcmp(key, "box_size") == 0) {
		bool large;
		if (strcmp(value, "large") == 0) large = true;
		else if (strcmp(value, "normal") == 0) large = false;
		else return of_set_error(error, error_size, source, section, key,
		                         "unsupported box_size value");
		if (is_defaults) defaults->large_box = large;
		else definition->large_box = large;
	} else if (strcmp(key, "text_size") == 0) {
		bool large;
		if (strcmp(value, "large") == 0) large = true;
		else if (strcmp(value, "normal") == 0) large = false;
		else return of_set_error(error, error_size, source, section, key,
		                         "unsupported text_size value");
		if (is_defaults) defaults->large_text = large;
		else definition->large_text = large;
	} else if (strcmp(key, "header") == 0) {
		int header;
		if (!of_parse_header(value, &header)) {
			char message[160];
			snprintf(message, sizeof(message),
			         "unsupported header value '%s'", value);
			return of_set_error(error, error_size, source, section, key, message);
		}
		if (is_defaults) defaults->header = header;
		else definition->header = header;
	} else if (strcmp(key, "dismiss") == 0) {
		if (strcmp(value, "mouse_press") != 0) {
			return of_set_error(error, error_size, source, section, key,
			                    "unsupported dismissal value");
		}
		if (is_defaults) defaults->dismiss = OF_DISMISS_MOUSE_PRESS;
		else definition->dismiss = OF_DISMISS_MOUSE_PRESS;
	} else if (strcmp(key, "diagnostic") == 0 && !is_defaults) {
		if (*diagnostic_seen) {
			return of_set_error(error, error_size, source, section, key,
			                    "duplicate diagnostic identifier");
		}
		ce_operand_feedback_id_t id = of_parse_diagnostic(value);
		if (id == CE_OPERAND_FEEDBACK_NONE) {
			return of_set_error(error, error_size, source, section, key,
			                    "unknown diagnostic identifier");
		}
		definition->diagnostic_id = id;
		*diagnostic_seen = true;
	} else {
		return of_set_error(error, error_size, source, section, key,
		                    "unsupported property");
	}
	return true;
}

static bool of_finish_section(
	of_definition_t *definition, bool diagnostic_seen, bool text_seen,
	const char *source, char *error, size_t error_size)
{
	if (definition == NULL) return true;
	if (!diagnostic_seen || definition->diagnostic_id == CE_OPERAND_FEEDBACK_NONE) {
		return of_set_error(error, error_size, source, definition->name,
		                    "diagnostic", "missing diagnostic identifier");
	}
	bool has_text = false;
	if (definition->text != NULL) {
		for (const char *character = definition->text; *character != '\0';
		     character++) {
			if (!isspace((unsigned char)*character)) {
				has_text = true;
				break;
			}
		}
	}
	if (!text_seen || !has_text) {
		return of_set_error(error, error_size, source, definition->name,
		                    "text_begin", "missing or empty text block");
	}
	if (!u8_is_valid(definition->text, strlen(definition->text))) {
		return of_set_error(error, error_size, source, definition->name,
		                    "text_begin", "text is not valid UTF-8");
	}
	return true;
}

static bool of_text_contains(const char *text, const char *term)
{
	return strstr(text, term) != NULL;
}

static bool of_word_character(char character)
{
	return (character >= 'A' && character <= 'Z') ||
	       (character >= 'a' && character <= 'z') ||
	       (character >= '0' && character <= '9') || character == '_';
}

static bool of_contains_standalone_word(
	const char *text, size_t text_length, const char *word)
{
	size_t word_length = strlen(word);
	for (size_t offset = 0; offset + word_length <= text_length; offset++) {
		if (memcmp(text + offset, word, word_length) != 0) continue;
		bool left_boundary = offset == 0 ||
			!of_word_character(text[offset - 1]);
		bool right_boundary = offset + word_length == text_length ||
			!of_word_character(text[offset + word_length]);
		if (left_boundary && right_boundary) return true;
	}
	return false;
}

static bool of_directive_contains_word(const char *text, const char *word)
{
	const char *cursor = text;
	while (*cursor != '\0') {
		const char *line = cursor;
		const char *end = strchr(line, '\n');
		size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
		size_t start = 0;
		while (start < length &&
		       (line[start] == ' ' || line[start] == '\t')) {
			start++;
		}
		if (length - start >= sizeof("@directive ") - 1 &&
		    memcmp(line + start, "@directive ",
		           sizeof("@directive ") - 1) == 0) {
			start += sizeof("@directive ") - 1;
			if (of_contains_standalone_word(
				    line + start, length - start, word)) {
				return true;
			}
		}
		cursor = end != NULL ? end + 1 : line + length;
	}
	return false;
}

static bool of_validate_authored_text(
	const of_definition_t *definition, const char *language,
	char *error, size_t error_size)
{
	const char *cursor = definition->text;
	unsigned int warnings = 0;
	unsigned int directives = 0;
	unsigned int explanations = 0;
	const char *prefixes[] = {"@warning ", "@directive ", "@syntax "};
	while (*cursor != '\0') {
		const char *line = cursor;
		const char *end = strchr(line, '\n');
		size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
		size_t start = 0;
		while (start < length &&
		       (line[start] == ' ' || line[start] == '\t')) {
			start++;
		}
		while (length > start &&
		       (line[length - 1] == ' ' || line[length - 1] == '\t' ||
		        line[length - 1] == '\r')) {
			length--;
		}
		size_t content_length = length - start;
		if (content_length > 0 && line[start] == '@') {
			bool recognized = false;
			for (size_t index = 0;
			     index < sizeof(prefixes) / sizeof(prefixes[0]); index++) {
				size_t prefix_length = strlen(prefixes[index]);
				if (content_length >= prefix_length &&
				    memcmp(line + start, prefixes[index], prefix_length) == 0) {
					if (content_length == prefix_length) {
						return of_set_error(
							error, error_size, language, definition->name,
							"text_begin", "authoring prefix has empty content");
					}
					if (index == 0) warnings++;
					else if (index == 1) directives++;
					recognized = true;
					break;
				}
			}
			if (!recognized) {
				return of_set_error(
					error, error_size, language, definition->name,
					"text_begin", "unknown authoring prefix");
			}
		} else if (content_length > 0) {
			explanations++;
		}
		cursor = end != NULL ? end + 1 : line + strlen(line);
	}
	if (warnings != 1 || directives != 1 || explanations == 0) {
		return of_set_error(
			error, error_size, language, definition->name, "text_begin",
			"expected one warning, one directive, and explanatory prose");
	}
	bool spanish = strcmp(language, "es") == 0;
	const char *register_term = spanish ? "Registro" : "Register";
	const char *other_register_term = spanish ? "Register" : "Registro";
	bool requires_register =
		definition->diagnostic_id ==
			CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION ||
		definition->diagnostic_id ==
			CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER;
	if (requires_register &&
	    !of_directive_contains_word(definition->text, register_term)) {
		return of_set_error(
			error, error_size, language, definition->name, "text_begin",
			"directive must name the register category in the active language");
	}
	if (of_contains_standalone_word(
		    definition->text, strlen(definition->text), other_register_term) ||
	    (spanish && of_contains_standalone_word(
			    definition->text, strlen(definition->text), "register"))) {
		return of_set_error(
			error, error_size, language, definition->name, "text_begin",
			"register category must use the active language");
	}
	if (definition->diagnostic_id ==
	        CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE &&
	    !of_text_contains(definition->text, "Output Buffer [ob]")) {
		return of_set_error(error, error_size, language, definition->name,
		                    "text_begin", "protected term 'Output Buffer [ob]' is missing");
	}
	if (definition->diagnostic_id ==
	        CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION &&
	    !of_text_contains(definition->text, "Input Buffer [ib]")) {
		return of_set_error(error, error_size, language, definition->name,
		                    "text_begin", "protected term 'Input Buffer [ib]' is missing");
	}
	if (definition->diagnostic_id ==
	        CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER &&
	    !of_text_contains(definition->text, "MOV")) {
		return of_set_error(error, error_size, language, definition->name,
		                    "text_begin", "protected term 'MOV' is missing");
	}
	return true;
}

static bool of_next_syntax(
	const char **cursor, const char **syntax, size_t *syntax_length)
{
	while (**cursor != '\0') {
		const char *line = *cursor;
		const char *end = strchr(line, '\n');
		size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
		size_t start = 0;
		while (start < length &&
		       (line[start] == ' ' || line[start] == '\t')) {
			start++;
		}
		while (length > start &&
		       (line[length - 1] == ' ' || line[length - 1] == '\t' ||
		        line[length - 1] == '\r')) {
			length--;
		}
		if (length - start >= sizeof("@syntax ") - 1 &&
		    memcmp(line + start, "@syntax ", sizeof("@syntax ") - 1) == 0) {
			*syntax = line + start + sizeof("@syntax ") - 1;
			*syntax_length = length - start - (sizeof("@syntax ") - 1);
			*cursor = end != NULL ? end + 1 : line + strlen(line);
			return true;
		}
		*cursor = end != NULL ? end + 1 : line + strlen(line);
	}
	return false;
}

static bool of_validate_syntax_contract(
	const of_definition_t *definition, const char *language,
	char *error, size_t error_size)
{
	const char *single_output[] = {"MOV [ob], rax"};
	const char *single_input[] = {"MOV rax, [ib]"};
	const char *buffer_transfer[] = {
		"MOV rax, [ib]",
		"MOV [ob], rax"
	};
	const char *const *expected = NULL;
	size_t expected_count = 0;
	switch (definition->diagnostic_id) {
	case CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE:
		expected = single_output;
		expected_count = sizeof(single_output) / sizeof(single_output[0]);
		break;
	case CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION:
		expected = single_input;
		expected_count = sizeof(single_input) / sizeof(single_input[0]);
		break;
	case CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER:
		expected = buffer_transfer;
		expected_count = sizeof(buffer_transfer) / sizeof(buffer_transfer[0]);
		break;
	case CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC:
		break;
	default:
		return of_set_error(error, error_size, language, definition->name,
		                    "diagnostic", "unsupported diagnostic identifier");
	}
	const char *cursor = definition->text;
	for (size_t index = 0; index < expected_count; index++) {
		const char *syntax = NULL;
		size_t length = 0;
		if (!of_next_syntax(&cursor, &syntax, &length) ||
		    strlen(expected[index]) != length ||
		    memcmp(syntax, expected[index], length) != 0) {
			return of_set_error(error, error_size, language, definition->name,
			                    "syntax", "syntax differs from the executable correction");
		}
	}
	const char *extra = NULL;
	size_t extra_length = 0;
	if (of_next_syntax(&cursor, &extra, &extra_length)) {
		return of_set_error(error, error_size, language, definition->name,
		                    "syntax", "unexpected extra syntax example");
	}
	return true;
}

bool of_validate_parity(
	const of_repository_t *english, const of_repository_t *spanish,
	char *error, size_t error_size)
{
	static const ce_operand_feedback_id_t expected_diagnostics[] = {
		CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE,
		CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION,
		CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER,
		CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC
	};
	if (error != NULL && error_size > 0) error[0] = '\0';
	if (english == NULL || spanish == NULL) {
		return of_set_error(error, error_size, "operand feedback",
		                    NULL, NULL, "both locale repositories are required");
	}
	if (english->count != sizeof(expected_diagnostics) /
	                      sizeof(expected_diagnostics[0]) ||
	    spanish->count != english->count) {
		return of_set_error(error, error_size, "operand feedback",
		                    NULL, "diagnostic", "incomplete locale diagnostic coverage");
	}
	if (strcmp(english->fallback_name, spanish->fallback_name) != 0) {
		return of_set_error(error, error_size, "operand feedback",
		                    NULL, "fallback", "locale fallback identities differ");
	}
	for (size_t index = 0; index < english->count; index++) {
		const of_definition_t *en = &english->definitions[index];
		const of_definition_t *es = &spanish->definitions[index];
		if (en->diagnostic_id != expected_diagnostics[index] ||
		    es->diagnostic_id != expected_diagnostics[index]) {
			return of_set_error(error, error_size, "operand feedback",
			                    es->name, "diagnostic",
			                    "locale diagnostic coverage or order differs");
		}
		if (strcmp(en->name, es->name) != 0) {
			return of_set_error(error, error_size, "operand feedback",
			                    es->name, "section",
			                    "locale section identities or order differ");
		}
		if (en->box != es->box || en->large_box != es->large_box ||
		    en->large_text != es->large_text || en->header != es->header ||
		    en->dismiss != es->dismiss) {
			return of_set_error(error, error_size, "operand feedback",
			                    en->name, "metadata",
			                    "locale behavior metadata differs");
		}
		if (!of_validate_authored_text(en, "en", error, error_size) ||
		    !of_validate_authored_text(es, "es", error, error_size)) {
			return false;
		}
		if (!of_validate_syntax_contract(en, "en", error, error_size) ||
		    !of_validate_syntax_contract(es, "es", error, error_size)) {
			return false;
		}
		const char *en_cursor = en->text;
		const char *es_cursor = es->text;
		const char *en_syntax = NULL;
		const char *es_syntax = NULL;
		size_t en_length = 0;
		size_t es_length = 0;
		for (;;) {
			bool en_has_syntax = of_next_syntax(
				&en_cursor, &en_syntax, &en_length);
			bool es_has_syntax = of_next_syntax(
				&es_cursor, &es_syntax, &es_length);
			if (en_has_syntax != es_has_syntax ||
			    (en_has_syntax &&
			     (en_length != es_length ||
			      memcmp(en_syntax, es_syntax, en_length) != 0))) {
				return of_set_error(error, error_size, "operand feedback",
				                    en->name, "syntax",
				                    "locale syntax examples differ");
			}
			if (!en_has_syntax) break;
		}
	}
	return true;
}

of_repository_t *of_load_stream(
	FILE *stream, const char *source_name, char *error, size_t error_size)
{
	if (error != NULL && error_size > 0) error[0] = '\0';
	if (stream == NULL || source_name == NULL) {
		of_set_error(error, error_size, source_name, NULL, NULL,
		             "invalid input stream");
		return NULL;
	}
	of_repository_t *repository = calloc(1, sizeof(*repository));
	if (repository == NULL) {
		of_set_error(error, error_size, source_name, NULL, NULL,
		             "allocation failed");
		return NULL;
	}
	of_defaults_t defaults = {
		.box = TX_CENTER_BOX,
		.large_box = true,
		.large_text = false,
		.header = TX_INS_FEEDBACK,
		.dismiss = OF_DISMISS_MOUSE_PRESS
	};
	of_definition_t *current = NULL;
	bool in_defaults = false;
	bool reading_text = false;
	bool diagnostic_seen = false;
	bool text_seen = false;
	char line[OF_LINE_CAPACITY];
	char section[64] = "operand_feedback";
	bool valid = true;

	while (fgets(line, sizeof(line), stream) != NULL) {
		if (strchr(line, '\n') == NULL && !feof(stream)) {
			valid = of_set_error(error, error_size, source_name, section,
			                     "line", "line exceeds parser buffer");
			break;
		}
		size_t raw_length = strcspn(line, "\r\n");
		line[raw_length] = '\0';
		char raw_line[OF_LINE_CAPACITY];
		memcpy(raw_line, line, raw_length + 1);
		char *text = of_trim(line);
		size_t length = strlen(text);
		if (reading_text) {
			if (strcmp(text, "text_end") == 0) {
				reading_text = false;
				continue;
			}
			if (!of_append_text(current, raw_line, raw_length,
			                    current->text != NULL)) {
				valid = of_set_error(error, error_size, source_name, section,
				                     "text_begin", "text allocation or size limit failed");
				break;
			}
			continue;
		}
		if (length == 0 || text[0] == '#' || text[0] == ';') continue;
		if (text[0] == '[') {
			if (length < 3 || text[length - 1] != ']') {
				valid = of_set_error(error, error_size, source_name, section,
				                     "section", "malformed section header");
				break;
			}
			if (!of_finish_section(current, diagnostic_seen, text_seen,
			                       source_name, error, error_size)) {
				valid = false;
				break;
			}
			text[length - 1] = '\0';
			char *name = text + 1;
			if (strlen(name) >= sizeof(section)) {
				valid = of_set_error(error, error_size, source_name, name,
				                     "section", "section name is too long");
				break;
			}
			strcpy(section, name);
			current = NULL;
			diagnostic_seen = false;
			text_seen = false;
			if (strcmp(name, "operand_feedback") == 0) {
				if (repository->has_format) {
					valid = of_set_error(error, error_size, source_name, name,
					                     "section", "duplicate root section");
					break;
				}
				continue;
			}
			if (strcmp(name, "defaults") == 0) {
				if (repository->has_defaults || repository->has_cases) {
					valid = of_set_error(error, error_size, source_name, name,
					                     "section", "defaults must appear once before cases");
					break;
				}
				repository->has_defaults = true;
				in_defaults = true;
				continue;
			}
			in_defaults = false;
			if (repository->count >= OF_MAX_DEFINITIONS ||
			    of_find_name(repository, name) != NULL) {
				valid = of_set_error(error, error_size, source_name, name,
				                     "section", "duplicate section or definition limit exceeded");
				break;
			}
			of_definition_t *definitions = realloc(
				repository->definitions,
				(repository->count + 1) * sizeof(*definitions));
			if (definitions == NULL) {
				valid = of_set_error(error, error_size, source_name, name,
				                     "section", "allocation failed");
				break;
			}
			repository->definitions = definitions;
			current = &repository->definitions[repository->count++];
			*current = (of_definition_t){
				.box = defaults.box,
				.large_box = defaults.large_box,
				.large_text = defaults.large_text,
				.header = defaults.header,
				.dismiss = defaults.dismiss
			};
			strcpy(current->name, name);
			repository->has_cases = true;
			continue;
		}
		if (strcmp(text, "text_begin") == 0) {
			if (current == NULL || text_seen) {
				valid = of_set_error(error, error_size, source_name, section,
				                     "text_begin", "text block is not allowed here or is duplicated");
				break;
			}
			reading_text = true;
			text_seen = true;
			continue;
		}
		if (strcmp(text, "text_end") == 0) {
			valid = of_set_error(error, error_size, source_name, section,
			                     "text_end", "text_end without text_begin");
			break;
		}
		char *equals = strchr(text, '=');
		if (equals == NULL) {
			valid = of_set_error(error, error_size, source_name, section,
			                     "property", "expected key = value");
			break;
		}
		*equals = '\0';
		char *key = of_trim(text);
		char *value = of_trim(equals + 1);
		if (strcmp(section, "operand_feedback") == 0) {
			if (strcmp(key, "format") == 0 && strcmp(value, "1") == 0 &&
			    !repository->has_format) {
				repository->has_format = true;
			} else if (strcmp(key, "fallback") == 0 &&
			           strlen(value) < sizeof(repository->fallback_name) &&
			           !repository->has_fallback) {
				strcpy(repository->fallback_name, value);
				repository->has_fallback = true;
			} else {
				valid = of_set_error(error, error_size, source_name, section,
				                     key, "unsupported, duplicate, or invalid root property");
				break;
			}
		} else if (in_defaults) {
			if (!of_apply_property(key, value, NULL, &defaults, true,
			                       &diagnostic_seen, error, error_size,
			                       source_name, section)) {
				valid = false;
				break;
			}
		} else if (current != NULL) {
			if (!of_apply_property(key, value, current, &defaults, false,
			                       &diagnostic_seen, error, error_size,
			                       source_name, section)) {
				valid = false;
				break;
			}
		} else {
			valid = of_set_error(error, error_size, source_name, section,
			                     key, "property outside a supported section");
			break;
		}
	}
	if (valid && ferror(stream)) {
		valid = of_set_error(error, error_size, source_name, section,
		                     "file", "read failed");
	}
	if (valid && reading_text) {
		valid = of_set_error(error, error_size, source_name, section,
		                     "text_end", "missing text_end");
	}
	if (valid && !of_finish_section(current, diagnostic_seen, text_seen,
	                                source_name, error, error_size)) {
		valid = false;
	}
	if (valid && (!repository->has_format || !repository->has_fallback)) {
		valid = of_set_error(error, error_size, source_name, "operand_feedback",
		                     !repository->has_format ? "format" : "fallback",
		                     "required root property is missing");
	}
	if (valid) {
		for (size_t index = 0; index < repository->count; index++) {
			for (size_t other = index + 1; other < repository->count; other++) {
				if (repository->definitions[index].diagnostic_id ==
				    repository->definitions[other].diagnostic_id) {
					valid = of_set_error(error, error_size, source_name,
						repository->definitions[other].name, "diagnostic",
						"duplicate diagnostic identifier");
					break;
				}
			}
			if (!valid) break;
		}
	}
	if (valid) {
		const of_definition_t *fallback = of_find_name(
			repository, repository->fallback_name);
		if (fallback == NULL) {
			valid = of_set_error(error, error_size, source_name,
			                     "operand_feedback", "fallback",
			                     "fallback section does not exist");
		} else if (fallback->diagnostic_id !=
		           CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC) {
			valid = of_set_error(error, error_size, source_name,
			                     fallback->name, "diagnostic",
			                     "fallback must use generic diagnostic identifier");
		}
	}
	if (!valid) {
		of_destroy(repository);
		return NULL;
	}
	return repository;
}

of_repository_t *of_load_file(const char *path, char *error, size_t error_size)
{
	if (path == NULL) {
		of_set_error(error, error_size, path, NULL, NULL, "missing file path");
		return NULL;
	}
	FILE *stream = fopen(path, "r");
	if (stream == NULL) {
		of_set_error(error, error_size, path, NULL, NULL, "could not open file");
		return NULL;
	}
	of_repository_t *repository = of_load_stream(stream, path, error, error_size);
	fclose(stream);
	return repository;
}

void of_destroy(of_repository_t *repository)
{
	if (repository == NULL) return;
	for (size_t index = 0; index < repository->count; index++) {
		free(repository->definitions[index].text);
	}
	free(repository->definitions);
	free(repository);
}

size_t of_definition_count(const of_repository_t *repository)
{
	return repository != NULL ? repository->count : 0;
}

const of_definition_t *of_definition_at(
	const of_repository_t *repository, size_t index)
{
	return repository != NULL && index < repository->count
		? &repository->definitions[index] : NULL;
}

const of_definition_t *of_fallback(const of_repository_t *repository)
{
	return repository != NULL
		? of_find_name(repository, repository->fallback_name) : NULL;
}

const of_definition_t *of_resolve(
	const of_repository_t *repository, ce_operand_feedback_id_t diagnostic_id)
{
	if (repository == NULL) return NULL;
	for (size_t index = 0; index < repository->count; index++) {
		if (repository->definitions[index].diagnostic_id == diagnostic_id) {
			return &repository->definitions[index];
		}
	}
	return of_fallback(repository);
}
