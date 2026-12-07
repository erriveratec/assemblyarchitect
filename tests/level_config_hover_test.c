#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "level_text_lt.h"
#include "test_level_fixtures.h"
#include "test_protected_text.h"
#include "utf8_u8.h"

static char *create_parser_fixture_root(void)
{
	char *root = malloc(64);
	assert(root != NULL);
	strcpy(root, "/tmp/assembly-level-parser-XXXXXX");
	assert(mkdtemp(root) != NULL);
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		char directory[128];
		int length = snprintf(directory, sizeof(directory), "%s/%02d",
		                      root, level_id);
		assert(length >= 0 && (size_t)length < sizeof(directory));
		assert(mkdir(directory, 0700) == 0);

		char path[160];
		level_text_path(path, sizeof(path), root, level_id);
		char contents[512];
		length = snprintf(
			contents, sizeof(contents),
			"[hover_message]\n"
			"en = FIXTURE ENGLISH HOVER %02d\n"
			"es = FIXTURE SPANISH HOVER %02d\n"
			"\n"
			"[challenge]\n"
			"en_begin\n"
			"Move the value from Input Buffer [ib] to Output Buffer [ob]\n"
			"en_end\n"
			"es_begin\n"
			"Mueve el valor de Input Buffer [ib] a Output Buffer [ob]\n"
			"es_end\n",
			level_id, level_id);
		assert(length > 0 && (size_t)length < sizeof(contents));
		write_file(path, contents, (size_t)length);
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

static void assert_content_contract(const char *root)
{
	assert(lt_init(root));
	for (int level_id = 0; level_id < LT_IMPLEMENTED_LEVEL_COUNT; level_id++) {
		lt_level_text_t english = {0};
		lt_level_text_t spanish = {0};
		assert(lt_get(level_id, L10N_ENGLISH, &english));
		assert(lt_get(level_id, L10N_SPANISH, &spanish));
		const char *english_values[] = {
			english.hover_message, english.challenge
		};
		const char *spanish_values[] = {
			spanish.hover_message, spanish.challenge
		};
		for (size_t index = 0; index < 2; index++) {
			assert(english_values[index] != NULL &&
			       english_values[index][0] != '\0');
			assert(spanish_values[index] != NULL &&
			       spanish_values[index][0] != '\0');
			assert(u8_is_valid(english_values[index],
			                   strlen(english_values[index])));
			assert(u8_is_valid(spanish_values[index],
			                   strlen(spanish_values[index])));
			assert(test_protected_text_tokens_match(
			    english_values[index], spanish_values[index]));
		}
	}
	lt_shutdown();
}

static void replace_level_text(const char *root, int level_id,
                               const char *needle, const char *replacement)
{
	char path[160];
	level_text_path(path, sizeof(path), root, level_id);
	size_t source_length = 0;
	char *source = read_file(path, &source_length);
	size_t changed_length = 0;
	char *changed = replace_once(source, needle, replacement, &changed_length);
	write_file(path, changed, changed_length);
	free(changed);
	free(source);
}

static char *mutated_root(const char *needle, const char *replacement)
{
	char *root = create_parser_fixture_root();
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
	    "en = FIXTURE ENGLISH HOVER 00", "en = "));
	assert_rejected(mutated_root(
	    "en = FIXTURE ENGLISH HOVER 00",
	    "fr = FIXTURE ENGLISH HOVER 00"));
	assert_rejected(mutated_root(
	    "en = FIXTURE ENGLISH HOVER 00",
	    "en = FIXTURE ENGLISH HOVER 00\nen = duplicate"));
	assert_rejected(mutated_root(
	    "en = FIXTURE ENGLISH HOVER 00\n",
	    ""));
	assert_rejected(mutated_root(
	    "en = FIXTURE ENGLISH HOVER 00",
	    "title = FIXTURE ENGLISH HOVER 00"));
	assert_rejected(mutated_root(
	    "[challenge]\n", "[challenge]\n[challenge]\n"));
	assert_rejected(mutated_root(
	    "en_end\n", "en_finish\n"));
	assert_rejected(mutated_root(
	    "es_begin\n", ""));
	assert_rejected(mutated_root(
	    "es_end\n", "es_end\nes_begin\nTexto duplicado\nes_end\n"));
	assert_rejected(mutated_root(
	    "Mueve el valor",
	    "Mov\xc3x el valor"));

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
	    "Move the value from Input Buffer [ib] to Output Buffer [ob]",
	    "Move the value from Input Buffer [ib]\nthrough rax\nto Output Buffer [ob]");
	assert(lt_validate_files(root, NULL));
	assert(lt_init(root));
	lt_level_text_t text = {0};
	assert(lt_get(0, L10N_ENGLISH, &text));
	assert(strcmp(text.challenge,
	              "Move the value from Input Buffer [ib]\nthrough rax\nto Output Buffer [ob]") == 0);
	assert(lt_get(3, L10N_SPANISH, &text));
	assert(strcmp(text.hover_message, "FIXTURE SPANISH HOVER 03") == 0);
	assert(lt_get(-1, L10N_ENGLISH, &text) == false);
	assert(!lt_get(LT_IMPLEMENTED_LEVEL_COUNT, L10N_SPANISH, &text));
	assert(!lt_get(0, (l10n_language_t)2, &text));
	lt_shutdown();
	lt_shutdown();
	remove_fixture_root(root);
}

static void test_allocation_failure_cleanup(void)
{
	char *root = create_parser_fixture_root();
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

static void test_production_text_contract_regressions(void)
{
	char *root = mutated_root("Move the value", "Route the value");
	replace_level_text(root, 0, "Mueve el valor", "Dirige el valor");
	assert(lt_validate_files(root, NULL));
	assert_content_contract(root);
	remove_fixture_root(root);

	root = mutated_root("Input Buffer [ib]", "Input Buffer [xyz]");
	assert(lt_validate_files(root, NULL));
	assert(lt_init(root));
	lt_level_text_t english = {0};
	lt_level_text_t spanish = {0};
	assert(lt_get(0, L10N_ENGLISH, &english));
	assert(lt_get(0, L10N_SPANISH, &spanish));
	assert(!test_protected_text_tokens_match(
	    english.challenge, spanish.challenge));
	lt_shutdown();
	remove_fixture_root(root);

	root = mutated_root("FIXTURE ENGLISH HOVER 00", "Hover [ib]");
	assert(lt_validate_files(root, NULL));
	assert(lt_init(root));
	assert(lt_get(0, L10N_ENGLISH, &english));
	assert(lt_get(0, L10N_SPANISH, &spanish));
	assert(!test_protected_text_tokens_match(
	    english.hover_message, spanish.hover_message));
	lt_shutdown();
	remove_fixture_root(root);
}

int main(void)
{
	assert(lt_validate_files("data/levels", stderr));
	assert_content_contract("data/levels");
	test_production_text_contract_regressions();
	char *root = create_parser_fixture_root();
	assert(lt_init(root));
	lt_level_text_t text = {0};
	assert(lt_get(8, L10N_ENGLISH, &text));
	assert(strcmp(text.hover_message, "FIXTURE ENGLISH HOVER 08") == 0);
	lt_shutdown();
	remove_fixture_root(root);
	test_parser_rejections();
	test_multiline_and_repository_lifecycle();
	test_allocation_failure_cleanup();
	puts("level-local text parser and migration tests passed");
	return 0;
}
