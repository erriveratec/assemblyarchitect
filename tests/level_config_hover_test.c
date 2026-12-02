#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "level_text_lt.h"
#include "utf8_u8.h"

static char fixture_english[] = "/tmp/assembly-level-text-en-XXXXXX";
static char fixture_spanish[] = "/tmp/assembly-level-text-es-XXXXXX";

static void remove_fixtures(void)
{
	unlink(fixture_english);
	unlink(fixture_spanish);
}

static char *read_file(const char *path, size_t *length)
{
	FILE *file = fopen(path, "rb");
	assert(file != NULL);
	assert(fseek(file, 0, SEEK_END) == 0);
	long file_size = ftell(file);
	assert(file_size >= 0);
	assert(fseek(file, 0, SEEK_SET) == 0);
	char *contents = malloc((size_t)file_size + 1);
	assert(contents != NULL);
	assert(fread(contents, 1, (size_t)file_size, file) == (size_t)file_size);
	assert(fclose(file) == 0);
	contents[file_size] = '\0';
	*length = (size_t)file_size;
	return contents;
}

static void write_file(const char *path, const char *contents, size_t length)
{
	FILE *file = fopen(path, "wb");
	assert(file != NULL);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static char *replace_once(const char *source, const char *needle,
                          const char *replacement, size_t *length)
{
	const char *found = strstr(source, needle);
	assert(found != NULL);
	size_t prefix = (size_t)(found - source);
	size_t source_length = strlen(source);
	size_t needle_length = strlen(needle);
	size_t replacement_length = strlen(replacement);
	assert(source_length - needle_length <= SIZE_MAX - replacement_length - 1);
	*length = source_length - needle_length + replacement_length;
	char *result = malloc(*length + 1);
	assert(result != NULL);
	memcpy(result, source, prefix);
	memcpy(result + prefix, replacement, replacement_length);
	memcpy(result + prefix + replacement_length,
	       found + needle_length, source_length - prefix - needle_length);
	result[*length] = '\0';
	return result;
}

static void assert_invalid_pair(const char *english, size_t english_length,
                                const char *spanish, size_t spanish_length)
{
	write_file(fixture_english, english, english_length);
	write_file(fixture_spanish, spanish, spanish_length);
	assert(!lt_validate_files(fixture_english, fixture_spanish, NULL));
}

static void assert_invalid_english(const char *base_english,
                                   const char *base_spanish,
                                   const char *needle,
                                   const char *replacement)
{
	size_t english_length = 0;
	char *english = replace_once(base_english, needle, replacement,
	                             &english_length);
	assert_invalid_pair(english, english_length, base_spanish,
	                    strlen(base_spanish));
	free(english);
}

static void test_repository_lookup(const char *english_path,
                                   const char *spanish_path)
{
	assert(lt_validate_files(english_path, spanish_path, NULL));
	assert(lt_init(english_path, spanish_path));
	lt_level_text_t text = {0};
	assert(lt_get(0, L10N_ENGLISH, &text));
	assert(strcmp(text.hover_message, "ARCHITECTURE INTRODUCTION") == 0);
	assert(strstr(text.challenge, "Input Buffer [ib]") != NULL);
	assert(lt_get(3, L10N_ENGLISH, &text));
	assert(strcmp(text.hover_message, "DATA ROUTING THROUGH BUFFERS") == 0);
	assert(lt_get(3, L10N_SPANISH, &text));
	assert(strcmp(text.hover_message,
	              "TRANSFERENCIA DE DATOS ENTRE BÚFERES") == 0);
	assert(u8_is_valid(text.hover_message, strlen(text.hover_message)));
	assert(strstr(text.challenge, "Input Buffer [ib]") != NULL);
	assert(strstr(text.challenge, "Output Buffer [ob]") != NULL);
	assert(lt_get(15, L10N_SPANISH, &text));
	assert(strstr(text.hover_message, "RAMIFICACIONES") != NULL);
	assert(strstr(text.challenge, "hasta encontrar 0") != NULL);
	assert(u8_is_valid(text.challenge, strlen(text.challenge)));
	assert(lt_get(8, L10N_ENGLISH, &text));
	assert(strcmp(text.hover_message, "UNCONDITIONAL CONTROL FLOW") == 0);
	assert(!lt_get(-1, L10N_ENGLISH, &text));
	assert(!lt_get(LT_IMPLEMENTED_LEVEL_COUNT, L10N_SPANISH, &text));
	assert(!lt_get(39, L10N_ENGLISH, &text));
	assert(!lt_get(0, (l10n_language_t)2, &text));
	lt_shutdown();
	lt_shutdown();
}

static void test_parser_rejections(const char *base_english,
                                   const char *base_spanish)
{
	assert_invalid_pair("", 0, base_spanish, strlen(base_spanish));
	assert_invalid_english(
		base_english, base_spanish,
		"hover_message = ARCHITECTURE INTRODUCTION",
		"hover_message = ");
	assert_invalid_english(
		base_english, base_spanish,
		"challenge = Move the value from the Input Buffer [ib] to the Output Buffer [ob]",
		"challenge = ");
	assert_invalid_english(
		base_english, base_spanish,
		"hover_message = ARCHITECTURE INTRODUCTION",
		"hover_message = ARCHITECTURE INTRODUCTION\ninput.count = 1");
	assert_invalid_english(
		base_english, base_spanish,
		"hover_message = ARCHITECTURE INTRODUCTION",
		"hover_message = ARCHITECTURE INTRODUCTION\nhover_message = duplicate");
	assert_invalid_english(
		base_english, base_spanish, "[level 0]", "[level 1]");
	size_t modified_length = 0;
	char *modified = malloc(strlen(base_english) + 32);
	assert(modified != NULL);
	snprintf(modified, strlen(base_english) + 32, "%s\n[level 0]\n", base_english);
	assert_invalid_pair(modified, strlen(modified), base_spanish,
	                    strlen(base_spanish));
	free(modified);
	assert_invalid_english(
		base_english, base_spanish, "[level 15]",
		"[level 16]");

	modified = replace_once(base_english, "[level 15]",
	                              "[level 39]", &modified_length);
	assert_invalid_pair(modified, modified_length, base_spanish,
	                    strlen(base_spanish));
	free(modified);

	size_t spanish_modified_length = 0;
	modified = replace_once(
		base_spanish, "hover_message = COMPOSICIÓN DE INSTRUCCIONES CON REGISTROS",
		"hover_message = REGISTER-BASED INSTRUCTION COMPOSITION",
		&spanish_modified_length);
	assert_invalid_pair(base_english, strlen(base_english), modified,
	                    spanish_modified_length);
	free(modified);

	modified = replace_once(
		base_spanish, "TRANSFERENCIA DE DATOS ENTRE BÚFERES",
		"TRANSFERENCIA DE DATOS ENTRE BUFFERS", &spanish_modified_length);
	assert_invalid_pair(base_english, strlen(base_english), modified,
	                    spanish_modified_length);
	free(modified);

	modified = replace_once(
		base_spanish,
		"Transfiere los valores de Input Buffer [ib] a Output Buffer [ob]",
		"Transfiere los valores entre buffers de Input Buffer [ib] a Output Buffer [ob]",
		&spanish_modified_length);
	assert_invalid_pair(base_english, strlen(base_english), modified,
	                    spanish_modified_length);
	free(modified);

	modified = replace_once(
		base_spanish, "Input Buffer [ib]",
		"Input Buffer [IB]", &spanish_modified_length);
	assert_invalid_pair(base_english, strlen(base_english), modified,
	                    spanish_modified_length);
	free(modified);

	const char *last_level = strstr(base_english, "[level 15]");
	assert(last_level != NULL);
	assert_invalid_pair(base_english, (size_t)(last_level - base_english),
	                    base_spanish, strlen(base_spanish));

	modified = replace_once(base_english, "[level 0]\n",
	                        "[level 0]\nunknown = value\n",
	                        &modified_length);
	assert_invalid_pair(modified, modified_length, base_spanish,
	                    strlen(base_spanish));
	free(modified);

	modified = replace_once(base_english, "ARCHITECTURE INTRODUCTION",
	                        "ARCHITECTURE \xc3", &modified_length);
	assert_invalid_pair(modified, modified_length, base_spanish,
	                    strlen(base_spanish));
	free(modified);

	char *with_nul = malloc(strlen(base_english) + 2);
	assert(with_nul != NULL);
	size_t prefix = (size_t)(strstr(base_english, "INTRODUCTION") -
	                         base_english);
	memcpy(with_nul, base_english, prefix);
	with_nul[prefix] = '\0';
	memcpy(with_nul + prefix + 1, base_english + prefix,
	       strlen(base_english) - prefix);
	assert_invalid_pair(with_nul, strlen(base_english) + 1, base_spanish,
	                    strlen(base_spanish));
	free(with_nul);

	char *overlong = malloc(strlen(base_english) + 1100);
	assert(overlong != NULL);
	size_t base_length = strlen(base_english);
	memcpy(overlong, base_english, base_length);
	memset(overlong + base_length, 'x', 1024);
	overlong[base_length + 1024] = '\n';
	overlong[base_length + 1025] = '\0';
	assert_invalid_pair(overlong, base_length + 1025, base_spanish,
	                    strlen(base_spanish));
	free(overlong);

	modified = replace_once(base_english, "[level 15]", "", &modified_length);
	assert_invalid_pair(modified, modified_length, base_spanish,
	                    strlen(base_spanish));
	free(modified);

	modified = replace_once(base_english, "[level 0]\n", "", &modified_length);
	assert_invalid_pair(modified, modified_length, base_spanish,
	                    strlen(base_spanish));
	free(modified);

	assert(!lt_validate_files("/tmp/assembly-level-text-missing",
	                          base_spanish, NULL));

	write_file(fixture_english, base_english, strlen(base_english) - 1);
	write_file(fixture_spanish, base_spanish, strlen(base_spanish) - 1);
	assert(lt_validate_files(fixture_english, fixture_spanish, NULL));
}

static void test_allocation_failure_cleanup(const char *english_path,
                                            const char *spanish_path)
{
	const size_t failure_points[] = {0, 31, 63};
	for (size_t index = 0;
	     index < sizeof(failure_points) / sizeof(failure_points[0]); index++) {
		lt_shutdown();
		lt_fail_allocation_after_for_testing(failure_points[index]);
		assert(!lt_init(english_path, spanish_path));
		lt_shutdown();
		lt_shutdown();
	}
	lt_fail_allocation_after_for_testing(SIZE_MAX);
	assert(lt_init(english_path, spanish_path));
	lt_shutdown();
}

int main(void)
{
	int english_fd = mkstemp(fixture_english);
	int spanish_fd = mkstemp(fixture_spanish);
	assert(english_fd >= 0 && spanish_fd >= 0);
	assert(close(english_fd) == 0);
	assert(close(spanish_fd) == 0);
	assert(atexit(remove_fixtures) == 0);

	size_t english_length = 0;
	size_t spanish_length = 0;
	char *english = read_file("data/level_text/en.cfg", &english_length);
	char *spanish = read_file("data/level_text/es.cfg", &spanish_length);
	assert(english_length > 0 && spanish_length > 0);

	test_repository_lookup("data/level_text/en.cfg",
	                       "data/level_text/es.cfg");
	test_parser_rejections(english, spanish);
	test_allocation_failure_cleanup("data/level_text/en.cfg",
	                                "data/level_text/es.cfg");

	free(english);
	free(spanish);
	puts("level text parser and repository tests passed");
	return 0;
}
