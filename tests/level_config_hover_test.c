#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "level_text_lt.h"
#include "utf8_u8.h"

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

static void level_text_path(char *path, size_t size, const char *root,
                            int level_id)
{
	int length = snprintf(path, size, "%s/%02d/text.cfg", root, level_id);
	assert(length >= 0 && (size_t)length < size);
}

static char *create_fixture_root(void)
{
	char *root = malloc(64);
	assert(root != NULL);
	strcpy(root, "/tmp/assembly-level-text-XXXXXX");
	assert(mkdtemp(root) != NULL);
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		char directory[128];
		int length = snprintf(directory, sizeof(directory), "%s/%02d",
		                      root, level_id);
		assert(length >= 0 && (size_t)length < sizeof(directory));
		assert(mkdir(directory, 0700) == 0);

		char source_path[128];
		char destination_path[160];
		length = snprintf(source_path, sizeof(source_path),
		                  "data/levels/%02d/text.cfg", level_id);
		assert(length >= 0 && (size_t)length < sizeof(source_path));
		level_text_path(destination_path, sizeof(destination_path), root,
		                level_id);
		size_t source_length = 0;
		char *source = read_file(source_path, &source_length);
		write_file(destination_path, source, source_length);
		free(source);
	}
	return root;
}

static void remove_fixture_root(char *root)
{
	if (root == NULL) return;
	for (int level_id = 0; level_id <= LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		char path[160];
		char directory[128];
		int length = snprintf(directory, sizeof(directory), "%s/%02d",
		                      root, level_id);
		assert(length >= 0 && (size_t)length < sizeof(directory));
		level_text_path(path, sizeof(path), root, level_id);
		unlink(path);
		rmdir(directory);
	}
	char alias_directory[128];
	int alias_length = snprintf(alias_directory, sizeof(alias_directory),
	                            "%s/000", root);
	assert(alias_length >= 0 && (size_t)alias_length < sizeof(alias_directory));
	char alias_text_path[160];
	alias_length = snprintf(alias_text_path, sizeof(alias_text_path),
	                        "%s/text.cfg", alias_directory);
	assert(alias_length >= 0 && (size_t)alias_length < sizeof(alias_text_path));
	unlink(alias_text_path);
	rmdir(alias_directory);
	char overflow_directory[128];
	alias_length = snprintf(
		overflow_directory, sizeof(overflow_directory),
		"%s/999999999999999999999999999999", root);
	assert(alias_length >= 0 &&
	       (size_t)alias_length < sizeof(overflow_directory));
	char overflow_text_path[160];
	alias_length = snprintf(overflow_text_path, sizeof(overflow_text_path),
	                        "%s/text.cfg", overflow_directory);
	assert(alias_length >= 0 &&
	       (size_t)alias_length < sizeof(overflow_text_path));
	unlink(overflow_text_path);
	rmdir(overflow_directory);
	assert(rmdir(root) == 0);
	free(root);
}

static char *read_snapshot_value(const char *path, int wanted_level,
                                 const char *wanted_field)
{
	FILE *file = fopen(path, "rb");
	assert(file != NULL);
	char line[1024];
	int current_level = -1;
	char *value = NULL;
	while (fgets(line, sizeof(line), file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';
		if (sscanf(line, "[level %d]", &current_level) == 1) continue;
		char *equals = strchr(line, '=');
		if (current_level != wanted_level || equals == NULL) continue;
		*equals = '\0';
		char *field = line;
		while (*field == ' ' || *field == '\t') field++;
		char *field_end = field + strlen(field);
		while (field_end > field &&
		       (field_end[-1] == ' ' || field_end[-1] == '\t')) {
			*--field_end = '\0';
		}
		if (strcmp(field, wanted_field) == 0) {
			value = strdup(equals + 2);
			assert(value != NULL);
			break;
		}
	}
	assert(fclose(file) == 0);
	assert(value != NULL);
	return value;
}

static void assert_migration_matches_snapshot(void)
{
	const char *snapshot_paths[] = {
		"tests/fixtures/level_text_legacy/en.cfg",
		"tests/fixtures/level_text_legacy/es.cfg"
	};
	const l10n_language_t languages[] = {L10N_ENGLISH, L10N_SPANISH};
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		for (size_t locale = 0; locale < 2; locale++) {
			lt_level_text_t actual = {0};
			assert(lt_get(level_id, languages[locale], &actual));
			char *hover = read_snapshot_value(
				snapshot_paths[locale], level_id, "hover_message");
			char *challenge = read_snapshot_value(
				snapshot_paths[locale], level_id, "challenge");
			assert(strcmp(actual.hover_message, hover) == 0);
			assert(strcmp(actual.challenge, challenge) == 0);
			assert(u8_is_valid(actual.hover_message,
			                   strlen(actual.hover_message)));
			assert(u8_is_valid(actual.challenge, strlen(actual.challenge)));
			free(hover);
			free(challenge);
		}
	}
}

static char *mutated_root(const char *needle, const char *replacement)
{
	char *root = create_fixture_root();
	char path[160];
	level_text_path(path, sizeof(path), root, 0);
	size_t source_length = 0;
	char *source = read_file(path, &source_length);
	size_t changed_length = 0;
	char *changed = replace_once(source, needle, replacement, &changed_length);
	write_file(path, changed, changed_length);
	free(changed);
	free(source);
	return root;
}

static void assert_rejected(char *root)
{
	assert(!lt_validate_files(root, NULL));
	remove_fixture_root(root);
}

static void test_parser_rejections(void)
{
	assert_rejected(mutated_root(
	    "en = ARCHITECTURE INTRODUCTION", "en = "));
	assert_rejected(mutated_root(
	    "en = ARCHITECTURE INTRODUCTION",
	    "fr = ARCHITECTURE INTRODUCTION"));
	assert_rejected(mutated_root(
	    "en = ARCHITECTURE INTRODUCTION",
	    "en = ARCHITECTURE INTRODUCTION\nen = duplicate"));
	assert_rejected(mutated_root(
	    "en = ARCHITECTURE INTRODUCTION\n",
	    ""));
	assert_rejected(mutated_root(
	    "en = ARCHITECTURE INTRODUCTION",
	    "title = ARCHITECTURE INTRODUCTION"));
	assert_rejected(mutated_root(
	    "[challenge]\n", "[challenge]\n[challenge]\n"));
	assert_rejected(mutated_root(
	    "en_end\n", "en_finish\n"));
	assert_rejected(mutated_root(
	    "es_begin\n", ""));
	assert_rejected(mutated_root(
	    "es_end\n", "es_end\nes_begin\nTexto duplicado\nes_end\n"));
	assert_rejected(mutated_root(
	    "INTRODUCCIÓN A LA ARQUITECTURA",
	    "INTRODUCCI\xc3xN A LA ARQUITECTURA"));

	char *root = create_fixture_root();
	char path[160];
	level_text_path(path, sizeof(path), root, 0);
	assert(unlink(path) == 0);
	assert_rejected(root);

	root = create_fixture_root();
	char directory[128];
	int length = snprintf(directory, sizeof(directory), "%s/16", root);
	assert(length >= 0 && (size_t)length < sizeof(directory));
	assert(mkdir(directory, 0700) == 0);
	level_text_path(path, sizeof(path), root, 16);
	write_file(path, "not implemented\n", strlen("not implemented\n"));
	assert_rejected(root);

	root = create_fixture_root();
	length = snprintf(directory, sizeof(directory), "%s/000", root);
	assert(length >= 0 && (size_t)length < sizeof(directory));
	assert(mkdir(directory, 0700) == 0);
	char alias_path[160];
	length = snprintf(alias_path, sizeof(alias_path), "%s/text.cfg", directory);
	assert(length >= 0 && (size_t)length < sizeof(alias_path));
	write_file(alias_path, "unimplemented alias\n",
	           strlen("unimplemented alias\n"));
	assert_rejected(root);

	root = create_fixture_root();
	length = snprintf(
		directory, sizeof(directory), "%s/999999999999999999999999999999",
		root);
	assert(length >= 0 && (size_t)length < sizeof(directory));
	assert(mkdir(directory, 0700) == 0);
	length = snprintf(alias_path, sizeof(alias_path), "%s/text.cfg", directory);
	assert(length >= 0 && (size_t)length < sizeof(alias_path));
	write_file(alias_path, "numeric overflow\n", strlen("numeric overflow\n"));
	assert_rejected(root);
}

static void test_multiline_and_repository_lifecycle(void)
{
	char *root = mutated_root(
	    "Move the value from the Input Buffer [ib] to the Output Buffer [ob]",
	    "Move the value from the Input Buffer [ib]\nthrough rax\nto the Output Buffer [ob]");
	assert(lt_validate_files(root, NULL));
	assert(lt_init(root));
	lt_level_text_t text = {0};
	assert(lt_get(0, L10N_ENGLISH, &text));
	assert(strcmp(text.challenge,
	              "Move the value from the Input Buffer [ib]\nthrough rax\nto the Output Buffer [ob]") == 0);
	assert(lt_get(3, L10N_SPANISH, &text));
	assert(strcmp(text.hover_message, "TRANSFERENCIA DE DATOS ENTRE BÚFERES") == 0);
	assert(lt_get(-1, L10N_ENGLISH, &text) == false);
	assert(!lt_get(LT_IMPLEMENTED_LEVEL_COUNT, L10N_SPANISH, &text));
	assert(!lt_get(0, (l10n_language_t)2, &text));
	lt_shutdown();
	lt_shutdown();
	remove_fixture_root(root);
}

static void test_allocation_failure_cleanup(void)
{
	char *root = create_fixture_root();
	const size_t failure_points[] = {0, 31, 63};
	for (size_t index = 0;
	     index < sizeof(failure_points) / sizeof(failure_points[0]); index++) {
		lt_shutdown();
		lt_fail_allocation_after_for_testing(failure_points[index]);
		assert(!lt_init(root));
		lt_shutdown();
		lt_shutdown();
	}
	lt_fail_allocation_after_for_testing(SIZE_MAX);
	assert(lt_init(root));
	lt_shutdown();
	remove_fixture_root(root);
}

int main(void)
{
	assert(lt_validate_files("data/levels", stderr));
	char *root = create_fixture_root();
	assert(lt_init(root));
	assert_migration_matches_snapshot();
	lt_level_text_t text = {0};
	assert(lt_get(8, L10N_ENGLISH, &text));
	assert(strcmp(text.hover_message, "UNCONDITIONAL CONTROL FLOW") == 0);
	lt_shutdown();
	remove_fixture_root(root);

	test_parser_rejections();
	test_multiline_and_repository_lifecycle();
	test_allocation_failure_cleanup();
	puts("level-local text parser and migration tests passed");
	return 0;
}
