#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "gameplay/operand_feedback_of.h"

static of_repository_t *load_text(const char *text, char *error, size_t error_size)
{
	FILE *stream = tmpfile();
	assert(stream != NULL);
	size_t length = strlen(text);
	assert(fwrite(text, 1, length, stream) == length);
	rewind(stream);
	of_repository_t *repository = of_load_stream(
		stream, "operand-feedback-test.cfg", error, error_size);
	fclose(stream);
	return repository;
}

static bool contains_standalone_word(const char *text, const char *word)
{
	size_t word_length = strlen(word);
	for (const char *match = strstr(text, word); match != NULL;
	     match = strstr(match + 1, word)) {
		unsigned char before = match == text ? '\0' : (unsigned char)match[-1];
		unsigned char after = (unsigned char)match[word_length];
		bool before_is_word =
			(before >= 'A' && before <= 'Z') ||
			(before >= 'a' && before <= 'z') ||
			(before >= '0' && before <= '9') || before == '_';
		bool after_is_word =
			(after >= 'A' && after <= 'Z') ||
			(after >= 'a' && after <= 'z') ||
			(after >= '0' && after <= '9') || after == '_';
		if (!before_is_word && !after_is_word) return true;
	}
	return false;
}

static void test_production_configuration(void)
{
	char error[512];
	of_repository_t *repository = of_load_file(
		"data/operand_feedback.cfg", error, sizeof(error));
	of_repository_t *spanish = of_load_file(
		"data/operand_feedback_es.cfg", error, sizeof(error));
	assert(repository != NULL && spanish != NULL && error[0] == '\0');
	assert(of_validate_parity(repository, spanish, error, sizeof(error)));
	assert(of_definition_count(repository) == 4);
	for (size_t index = 0; index < of_definition_count(repository); index++) {
		const of_definition_t *definition =
			of_definition_at(repository, index);
		assert(definition != NULL);
		assert(definition->box == TX_CENTER_BOX);
		assert(definition->large_box);
		assert(!definition->large_text);
		assert(definition->header == TX_INS_FEEDBACK);
		assert(definition->dismiss == OF_DISMISS_MOUSE_PRESS);
	}
	const of_definition_t *output = of_resolve(
		repository, CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE);
	const of_definition_t *input = of_resolve(
		repository, CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION);
	const of_definition_t *buffers = of_resolve(
		repository, CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER);
	const of_definition_t *fallback = of_fallback(repository);
	assert(output != NULL && input != NULL && buffers != NULL && fallback != NULL);
	assert(output->box == TX_CENTER_BOX && output->large_box && !output->large_text);
	assert(output->header == TX_INS_FEEDBACK &&
	       output->dismiss == OF_DISMISS_MOUSE_PRESS);
	assert(strstr(output->text, "@warning INVALID SOURCE OPERAND") != NULL);
	assert(strstr(output->text, "@directive") != NULL);
	assert(strstr(output->text, "@syntax MOV [ob], rax") != NULL);
	assert(strstr(input->text, "Input Buffer [ib] is read-only") != NULL);
	assert(strstr(input->text, "@warning INVALID DESTINATION OPERAND") != NULL);
	assert(strstr(buffers->text, "@syntax MOV rax, [ib]") != NULL);
	assert(strstr(buffers->text, "@syntax MOV [ob], rax") != NULL);
	assert(strstr(buffers->text,
	              "@warning COMBINATION NOT ALLOWED") != NULL);
	assert(strstr(buffers->text,
	              "MOV cannot copy directly between buffers.") != NULL);
	assert(strstr(fallback->text,
	              "@warning OPERAND COMBINATION NOT ALLOWED") != NULL);
	const of_definition_t *spanish_input = of_resolve(
		spanish, CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION);
	const of_definition_t *spanish_buffers = of_resolve(
		spanish, CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER);
	assert(spanish_input != NULL);
	assert(spanish_buffers != NULL);
	assert(strstr(spanish_input->text,
	              "Input Buffer [ib] es de solo lectura") != NULL);
	assert(strstr(spanish_input->text,
	              "@directive Carga [ib] en un Registro:") != NULL);
	assert(strstr(spanish_buffers->text,
	              "@directive Mueve el valor mediante un Registro:") != NULL);
	assert(strstr(input->text,
	              "@directive Read [ib] into a Register:") != NULL);
	assert(strstr(buffers->text,
	              "@directive Move through a Register:") != NULL);
	for (size_t index = 0; index < of_definition_count(spanish); index++) {
		const of_definition_t *definition =
			of_definition_at(spanish, index);
		assert(definition != NULL);
		assert(!contains_standalone_word(definition->text, "Register"));
	}
	assert(of_resolve(repository, CE_OPERAND_FEEDBACK_NONE) == fallback);
	of_destroy(repository);
	of_destroy(spanish);
}

static of_repository_t *load_replaced_file(
	const char *path, const char *before, const char *after,
	char *error, size_t error_size)
{
	FILE *file = fopen(path, "rb");
	assert(file != NULL);
	assert(fseek(file, 0, SEEK_END) == 0);
	long file_size = ftell(file);
	assert(file_size > 0 && file_size < 8192);
	assert(fseek(file, 0, SEEK_SET) == 0);
	char original[8192];
	size_t length = fread(original, 1, (size_t)file_size, file);
	fclose(file);
	assert(length == (size_t)file_size);
	original[length] = '\0';
	char *match = strstr(original, before);
	assert(match != NULL);
	size_t before_length = strlen(before);
	size_t after_length = strlen(after);
	size_t match_offset = (size_t)(match - original);
	char mutated[8192];
	assert(match_offset + after_length + length - match_offset -
	       before_length < sizeof(mutated));
	memcpy(mutated, original, match_offset);
	memcpy(mutated + match_offset, after, after_length);
	memcpy(mutated + match_offset + after_length,
	       original + match_offset + before_length,
	       length - match_offset - before_length);
	size_t mutated_length = length - before_length + after_length;
	mutated[mutated_length] = '\0';
	return load_text(mutated, error, error_size);
}

static of_repository_t *load_without_buffer_case(
	char *error, size_t error_size)
{
	FILE *file = fopen("data/operand_feedback_es.cfg", "rb");
	assert(file != NULL);
	assert(fseek(file, 0, SEEK_END) == 0);
	long file_size = ftell(file);
	assert(file_size > 0 && file_size < 8192);
	assert(fseek(file, 0, SEEK_SET) == 0);
	char original[8192];
	size_t length = fread(original, 1, (size_t)file_size, file);
	fclose(file);
	assert(length == (size_t)file_size);
	original[length] = '\0';
	char *section = strstr(original, "[mov_buffer_to_buffer]\n");
	char *next_section = section != NULL
		? strstr(section, "[incompatible_operand_generic]\n") : NULL;
	assert(section != NULL && next_section != NULL);
	char mutated[8192];
	size_t prefix_length = (size_t)(section - original);
	size_t suffix_length = length - (size_t)(next_section - original);
	memcpy(mutated, original, prefix_length);
	memcpy(mutated + prefix_length, next_section, suffix_length);
	mutated[prefix_length + suffix_length] = '\0';
	return load_text(mutated, error, error_size);
}

static void test_locale_parity_rejects_drift(void)
{
	char error[512];
	of_repository_t *english = of_load_file(
		"data/operand_feedback.cfg", error, sizeof(error));
	of_repository_t *spanish = of_load_file(
		"data/operand_feedback_es.cfg", error, sizeof(error));
	assert(english != NULL && spanish != NULL);
	assert(of_validate_parity(english, spanish, error, sizeof(error)));
	of_destroy(spanish);

	of_repository_t *changed = load_replaced_file(
		"data/operand_feedback_es.cfg", "MOV rax, [ib]",
		"mov rax, [ib]", error, sizeof(error));
	assert(english != NULL && changed != NULL);
	assert(!of_validate_parity(english, changed, error, sizeof(error)));
	assert(strstr(error, "syntax") != NULL);
	of_destroy(changed);

	changed = load_replaced_file(
		"data/operand_feedback_es.cfg", "header = instruction_feedback",
		"header = instruction", error, sizeof(error));
	assert(changed != NULL);
	assert(!of_validate_parity(english, changed, error, sizeof(error)));
	assert(strstr(error, "behavior metadata differs") != NULL);
	of_destroy(changed);

	changed = load_replaced_file(
		"data/operand_feedback_es.cfg", "@warning ",
		"@advertencia ", error, sizeof(error));
	assert(changed != NULL);
	assert(!of_validate_parity(english, changed, error, sizeof(error)));
	assert(strstr(error, "unknown authoring prefix") != NULL);
	of_destroy(changed);

	changed = load_replaced_file(
		"data/operand_feedback_es.cfg", "Output Buffer [ob]",
		"Output Buffer [OB]", error, sizeof(error));
	assert(changed != NULL);
	assert(!of_validate_parity(english, changed, error, sizeof(error)));
	assert(strstr(error, "protected term") != NULL);
	of_destroy(changed);

	static const struct {
		const char *before;
		const char *after;
		const char *error_fragment;
	} terminology_mutations[] = {
		{"Carga [ib] en un Registro:",
		 "Carga [ib] en un Register:", "active language"},
		{"Carga [ib] en un Registro:",
		 "Carga [ib] en un registro:", "active language"},
		{"Carga [ib] en un Registro:",
		 "Carga [ib] en un Registro Register:", "active language"},
		{"@syntax MOV rax, [ib]", "@syntax MOV RAX, [ib]", "syntax"},
		{"@syntax MOV rax, [ib]", "@syntax mov rax, [ib]", "syntax"},
		{"@syntax MOV rax, [ib]", "@syntax MOV rax, [IB]", "syntax"},
		{"@syntax MOV [ob], rax", "@syntax MOV [OB], rax", "syntax"},
		{"@syntax MOV rax, [ib]\n@syntax MOV [ob], rax",
		 "@syntax MOV [ob], rax\n@syntax MOV rax, [ib]", "syntax"}
	};
	for (size_t index = 0;
	     index < sizeof(terminology_mutations) /
	             sizeof(terminology_mutations[0]); index++) {
		changed = load_replaced_file(
			"data/operand_feedback_es.cfg",
			terminology_mutations[index].before,
			terminology_mutations[index].after,
			error, sizeof(error));
		assert(changed != NULL);
		assert(!of_validate_parity(english, changed, error, sizeof(error)));
		assert(strstr(error, terminology_mutations[index].error_fragment) != NULL);
		of_destroy(changed);
	}

	changed = load_without_buffer_case(error, sizeof(error));
	assert(changed != NULL);
	assert(!of_validate_parity(english, changed, error, sizeof(error)));
	assert(strstr(error, "incomplete locale diagnostic coverage") != NULL);
	of_destroy(changed);

	of_destroy(english);
}

static const char *minimal_configuration =
	"[operand_feedback]\nformat = 1\nfallback = generic\n"
	"[defaults]\nbox = center\nbox_size = large\ntext_size = normal\n"
	"dismiss = mouse_press\n"
	"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
	"text_begin\n@warning GENERIC\n@directive Continue\ntext_end\n"
	"[large_case]\ndiagnostic = MOV_OUTPUT_BUFFER_AS_SOURCE\n"
	"text_size = large\nheader = instruction\n"
	"text_begin\n@syntax MOV [ob], rax\ntext_end\n";

static void assert_rejected(const char *text, const char *expected)
{
	char error[512];
	of_repository_t *repository = load_text(text, error, sizeof(error));
	assert(repository == NULL);
	assert(error[0] != '\0');
	assert(strstr(error, expected) != NULL);
}

static void test_invalid_configuration_cases(void)
{
	char unknown_diagnostic[1024];
	snprintf(unknown_diagnostic, sizeof(unknown_diagnostic),
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[generic]\ndiagnostic = UNKNOWN_ID\ntext_begin\nText\ntext_end\n");
	assert_rejected(unknown_diagnostic, "unknown diagnostic identifier");

	static const char duplicate_diagnostic[] =
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nGeneric\ntext_end\n"
		"[another]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nDuplicate\ntext_end\n";
	assert_rejected(duplicate_diagnostic, "duplicate diagnostic identifier");

	static const char malformed_text[] =
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nMissing end\n";
	assert_rejected(malformed_text, "missing text_end");

	static const char missing_fallback[] =
		"[operand_feedback]\nformat = 1\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nGeneric\ntext_end\n";
	assert_rejected(missing_fallback, "fallback");

	static const char missing_fallback_section[] =
		"[operand_feedback]\nformat = 1\nfallback = absent\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nGeneric\ntext_end\n";
	assert_rejected(missing_fallback_section, "fallback section does not exist");

	static const char unsupported_value[] =
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[defaults]\nbox = nowhere\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nGeneric\ntext_end\n";
	assert_rejected(unsupported_value, "unsupported box value");
}

static void test_unknown_header_diagnostic(void)
{
	static const char text[] =
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[defaults]\nheader = unknown_feedback_header\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\nFallback\ntext_end\n";
	char error[512];
	of_repository_t *repository = load_text(text, error, sizeof(error));
	assert(repository == NULL);
	assert(strstr(error, "operand-feedback-test.cfg") != NULL);
	assert(strstr(error, "section 'defaults'") != NULL);
	assert(strstr(error, "property 'header'") != NULL);
	assert(strstr(error, "unknown_feedback_header") != NULL);
}

static void test_defaults_and_fallback_resolution(void)
{
	char error[512];
	of_repository_t *repository = load_text(
		minimal_configuration, error, sizeof(error));
	assert(repository != NULL && error[0] == '\0');
	const of_definition_t *definition = of_definition_at(repository, 0);
	assert(definition != NULL);
	assert(definition->box == TX_CENTER_BOX);
	assert(definition->large_box && !definition->large_text);
	assert(definition->header == TX_INS_FEEDBACK);
	assert(definition->dismiss == OF_DISMISS_MOUSE_PRESS);
	assert(of_resolve(repository,
	                  CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER) == definition);
	assert(strcmp(definition->text, "@warning GENERIC\n@directive Continue") == 0);
	const of_definition_t *large_definition = of_definition_at(repository, 1);
	assert(large_definition != NULL && large_definition->large_box);
	assert(large_definition->large_text);
	assert(large_definition->header == TX_INS);
	of_destroy(repository);
}

static void test_invalid_utf8_is_rejected(void)
{
	static const char invalid_utf8[] =
		"[operand_feedback]\nformat = 1\nfallback = generic\n"
		"[generic]\ndiagnostic = INCOMPATIBLE_OPERAND_GENERIC\n"
		"text_begin\n@warning BAD\nDescription \xC3" "x\n"
		"@directive Continue\ntext_end\n";
	assert_rejected(invalid_utf8, "not valid UTF-8");
}

int main(void)
{
	test_production_configuration();
	test_locale_parity_rejects_drift();
	test_invalid_configuration_cases();
	test_defaults_and_fallback_resolution();
	test_unknown_header_diagnostic();
	test_invalid_utf8_is_rejected();
	return 0;
}
