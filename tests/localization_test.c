#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "localization_l10n.h"

static long allocations_before_failure = -1;

static void *test_malloc(size_t size)
{
	if (allocations_before_failure == 0) return NULL;
	if (allocations_before_failure > 0) allocations_before_failure--;
	return malloc(size);
}

static void *test_realloc(void *ptr, size_t size)
{
	if (allocations_before_failure == 0) return NULL;
	if (allocations_before_failure > 0) allocations_before_failure--;
	return realloc(ptr, size);
}

#define malloc test_malloc
#define realloc test_realloc
#include "../source/localization_l10n.c"
#undef malloc
#undef realloc

typedef struct fixture_t {
	char path[64];
} fixture_t;

static fixture_t fixture(const void *data, size_t length)
{
	fixture_t result = {"/tmp/assembly-localization-XXXXXX"};
	int fd = mkstemp(result.path);
	assert(fd >= 0);
	FILE *file = fdopen(fd, "wb");
	assert(file != NULL);
	assert(fwrite(data, 1, length, file) == length);
	assert(fclose(file) == 0);
	return result;
}

static fixture_t text_fixture(const char *text)
{
	return fixture(text, strlen(text));
}

static void discard(fixture_t *file)
{
	assert(unlink(file->path) == 0);
}

static fixture_t catalog_fixture(const char *path, const char *omitted, const char *extra)
{
	FILE *source = fopen(path, "rb");
	assert(source != NULL);
	fixture_t result = text_fixture("");
	FILE *output = fopen(result.path, "wb");
	assert(output != NULL);
	char line[1024];
	while (fgets(line, sizeof(line), source) != NULL) {
		if (omitted != NULL && strncmp(line, omitted, strlen(omitted)) == 0 &&
		    line[strlen(omitted)] == ' ') continue;
		assert(fputs(line, output) >= 0);
	}
	assert(!ferror(source));
	if (extra != NULL) assert(fputs(extra, output) >= 0);
	assert(fclose(source) == 0);
	assert(fclose(output) == 0);
	return result;
}

static bool validate(const char *english, const char *spanish)
{
	FILE *output = tmpfile();
	assert(output != NULL);
	bool result = l10n_validate_files(english, spanish, output);
	assert(fclose(output) == 0);
	return result;
}

static long allocation_count_for_entries(size_t count)
{
	long allocations = 0;
	size_t capacity = 0;
	for (size_t entry = 0; entry < count; entry++) {
		if (entry == capacity) {
			capacity = capacity == 0 ? 16 : capacity * 2;
			allocations++;
		}
		allocations += 2;
	}
	return allocations;
}

static void test_incomplete_english_init(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", "message.ready", NULL);
	l10n_status_t status = l10n_init(en.path, "data/locales/es.cfg");
	if (status != L10N_ERROR) {
		l10n_shutdown();
		discard(&en);
		assert(status == L10N_ERROR);
	}
	assert(l10n_lookup_key(L10N_KEY_MESSAGE_READY).status == L10N_NOT_INITIALIZED);
	l10n_shutdown();
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	l10n_shutdown();
	discard(&en);
}

static void test_english_registry_initialization(void)
{
	fixture_t missing_one = catalog_fixture("data/locales/en.cfg", "message.ready", NULL);
	fixture_t missing_two = catalog_fixture(missing_one.path, "language.english", NULL);
	fixture_t spanish_same = catalog_fixture("data/locales/es.cfg", "message.ready", NULL);
	fixture_t spanish_other = catalog_fixture("data/locales/es.cfg", "navigation.back", NULL);
	const char *spanish[] = {"data/locales/es.cfg", spanish_same.path, spanish_other.path};
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved = dup(STDERR_FILENO);
	assert(saved >= 0 && dup2(fileno(capture), STDERR_FILENO) >= 0);
	for (size_t i = 0; i < sizeof(spanish) / sizeof(spanish[0]); i++) {
		assert(l10n_lookup("before.init").status == L10N_NOT_INITIALIZED);
		assert(l10n_state.diagnostic_count != 0);
		assert(l10n_init(missing_one.path, spanish[i]) == L10N_ERROR);
		assert(!l10n_state.initialized && !l10n_state.spanish_available);
		assert(l10n_state.english.entries == NULL && l10n_state.english.count == 0);
		assert(l10n_state.spanish.entries == NULL && l10n_state.spanish.count == 0);
		assert(l10n_state.diagnostic_count == 0 && !l10n_state.diagnostics_full);
		assert(l10n_set_language(L10N_SPANISH) == L10N_NOT_INITIALIZED);
		assert(l10n_lookup_key(L10N_KEY_MESSAGE_READY).status == L10N_NOT_INITIALIZED);
		l10n_shutdown();
		l10n_shutdown();
	}
	assert(l10n_init(missing_two.path, spanish_same.path) == L10N_ERROR);
	assert(l10n_lookup_key(L10N_KEY_LANGUAGE_ENGLISH).status == L10N_NOT_INITIALIZED);
	assert(l10n_init("data/locales/en.cfg", spanish_same.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	l10n_result_t result = l10n_lookup_key(L10N_KEY_MESSAGE_READY);
	assert(result.status == L10N_FALLBACK && strcmp(result.text, "System ready") == 0);
	l10n_shutdown();
	assert(l10n_lookup("before.init").status == L10N_NOT_INITIALIZED);
	assert(l10n_init("/nonexistent/assembly-locale", spanish_same.path) == L10N_ERROR);
	assert(l10n_state.diagnostic_count == 0 && !l10n_state.diagnostics_full);
	l10n_shutdown();
	fflush(stderr);
	assert(dup2(saved, STDERR_FILENO) >= 0);
	assert(close(saved) == 0);
	rewind(capture);
	char output[4096] = {0};
	assert(fread(output, 1, sizeof(output) - 1, capture) > 0);
	const char *first = strstr(output, "en missing registered key 'language.english'");
	const char *second = first == NULL ? NULL :
		strstr(first, "en missing registered key 'message.ready'");
	assert(first != NULL && second != NULL && first < second);
	assert(fclose(capture) == 0);
	discard(&missing_one);
	discard(&missing_two);
	discard(&spanish_same);
	discard(&spanish_other);

	fixture_t extra = catalog_fixture("data/locales/en.cfg", NULL, "future.data = Future\n");
	assert(!validate(extra.path, "data/locales/es.cfg"));
	assert(l10n_init(extra.path, "data/locales/es.cfg") == L10N_OK);
	result = l10n_lookup("future.data");
	assert(result.status == L10N_OK && strcmp(result.text, "Future") == 0);
	l10n_shutdown();
	discard(&extra);
}

static void test_lifecycle_and_lookup(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL,
	                               "# comment\r\n\nui.one = One\r\nui.two = Two\nui.three = Three");
	fixture_t es = text_fixture("ui.one = Español: ¡pingüino! ¿Sí?\nui.three = Tres\n");
	l10n_shutdown();
	assert(l10n_lookup("ui.one").status == L10N_NOT_INITIALIZED);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_init(en.path, es.path) == L10N_ALREADY_INITIALIZED);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(strcmp(l10n_language_code(L10N_ENGLISH), "en") == 0);
	assert(strcmp(l10n_language_code(L10N_SPANISH), "es") == 0);
	assert(l10n_language_code((l10n_language_t)99) == NULL);
	l10n_language_t language = L10N_ENGLISH;
	assert(l10n_language_from_code("es", &language) && language == L10N_SPANISH);
	assert(l10n_language_from_code("en", &language) && language == L10N_ENGLISH);
	assert(!l10n_language_from_code(NULL, &language));
	assert(!l10n_language_from_code("", &language));
	assert(!l10n_language_from_code("fr", &language));
	assert(!l10n_language_from_code("en", NULL));
	assert(l10n_set_language((l10n_language_t)-1) == L10N_INVALID_ARGUMENT);
	assert(l10n_current_language() == L10N_ENGLISH);
	l10n_result_t result = l10n_lookup("ui.one");
	assert(result.status == L10N_OK && strcmp(result.text, "One") == 0);
	const char *borrowed = result.text;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(strcmp(borrowed, "One") == 0);
	result = l10n_lookup("ui.one");
	assert(result.status == L10N_OK && strcmp(result.text, "Español: ¡pingüino! ¿Sí?") == 0);
	allocations_before_failure = 0;
	assert(l10n_lookup("ui.one").status == L10N_OK);
	result = l10n_lookup("ui.two");
	assert(result.status == L10N_FALLBACK && strcmp(result.text, "Two") == 0);
	allocations_before_failure = -1;
	assert(l10n_lookup("ui.absent").status == L10N_MISSING);
	assert(l10n_lookup(NULL).status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("").status == L10N_INVALID_ARGUMENT);
	assert(!validate(en.path, es.path));
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	l10n_shutdown();
	l10n_shutdown();
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(l10n_lookup("ui.one").status == L10N_NOT_INITIALIZED);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_NOT_INITIALIZED);
	discard(&en);
	discard(&es);
}

static void assert_invalid(const void *bytes, size_t length)
{
	fixture_t en = fixture(bytes, length);
	fixture_t es = text_fixture("ui.one = Uno\n");
	assert(!validate(en.path, es.path));
	assert(l10n_init(en.path, es.path) == L10N_ERROR);
	assert(l10n_lookup("ui.one").status == L10N_NOT_INITIALIZED);
	l10n_shutdown();
	discard(&en);
	discard(&es);
}

static void test_parser(void)
{
	const char *bad[] = {
		"", "# only comment\n", "= value\n", "a = \n", "a value\n",
		"a == value\nb = x\nb = y\n", "a = x\na = y\n",
		"a = x\\n\n", "a..b = x\n", "a = \xc0\x80\n",
		"a = \xe0\x80\x80\n", "a = \xed\xa0\x80\n",
		"a = \xf4\x90\x80\x80\n", "a = \xe2\x82\n",
		"a = \x80\n", "a = \xf5\x80\x80\x80\n"
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		assert_invalid(bad[i], strlen(bad[i]));
	}
	const char nul[] = {'a', ' ', '=', ' ', 'x', '\0', 'y', '\n'};
	assert_invalid(nul, sizeof(nul));
	char long_key[140];
	memset(long_key, 'a', 129);
	memcpy(long_key + 129, " = x\n", 6);
	assert_invalid(long_key, 134);
	char *long_value = malloc(8200);
	assert(long_value != NULL);
	memcpy(long_value, "a = ", 4);
	memset(long_value + 4, 'x', 8193);
	long_value[8197] = '\n';
	assert_invalid(long_value, 8198);
	free(long_value);
	fixture_t en = text_fixture("a = ASCII\nb = \xc2\xa1\nc = \xe2\x82\xac\nd = \xf0\x9f\x98\x80\n");
	fixture_t es = text_fixture("a = ASCII\nb = \xc2\xa1\nc = \xe2\x82\xac\nd = \xf0\x9f\x98\x80\n");
	FILE *output = tmpfile();
	assert(output != NULL);
	l10n_catalog_t english = {0}, spanish = {0};
	assert(l10n_load(en.path, &english, output));
	assert(l10n_load(es.path, &spanish, output));
	assert(l10n_parity(&english, &spanish, output));
	l10n_destroy_catalog(&english);
	l10n_destroy_catalog(&spanish);
	assert(fclose(output) == 0);
	discard(&en);
	discard(&es);
}

static void test_parity_and_unavailable(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL, "a = One\nb = Two\n");
	fixture_t es = text_fixture("a = Uno\nc = Tres\n");
	FILE *output = tmpfile();
	assert(output != NULL);
	assert(!l10n_validate_files(en.path, es.path, output));
	rewind(output);
	char buffer[4096] = {0};
	assert(fread(buffer, 1, sizeof(buffer) - 1, output) > 0);
	const char *missing = strstr(buffer, "es missing key 'b'");
	const char *extra = strstr(buffer, "en missing key 'c'");
	assert(missing != NULL && extra != NULL && missing < extra);
	fclose(output);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_lookup("c").status == L10N_MISSING);
	l10n_shutdown();
	assert(l10n_init(en.path, "/nonexistent/assembly-locale") == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	assert(l10n_current_language() == L10N_ENGLISH);
	l10n_shutdown();
	assert(l10n_init("/nonexistent/assembly-locale", es.path) == L10N_ERROR);
	l10n_shutdown();
	assert(!validate("/nonexistent/assembly-locale", es.path));
	assert(!validate(en.path, "/nonexistent/assembly-locale"));
	discard(&es);
	es = text_fixture("a = x\na = y\n");
	assert(!validate(en.path, es.path));
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	l10n_shutdown();
	discard(&es);
	es = text_fixture("");
	assert(!validate(en.path, es.path));
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	l10n_shutdown();
	discard(&es);
	es = text_fixture("a = \xed\xa0\x80\n");
	assert(!validate(en.path, es.path));
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	l10n_shutdown();
	assert(!validate("/", es.path));
	assert(!validate(en.path, "/"));
	assert(l10n_init("/", es.path) == L10N_ERROR);
	assert(l10n_init(en.path, "/") == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	l10n_shutdown();
	discard(&en);
	discard(&es);
}

static void test_allocation_failures(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL, "a = One\nb = Two\n");
	fixture_t es = text_fixture("a = Uno\nb = Dos\n");
	const long english_allocations =
		allocation_count_for_entries((size_t)L10N_KEY_COUNT + 2);
	for (long fail = 0; fail < english_allocations; fail++) {
		allocations_before_failure = fail;
		assert(l10n_init(en.path, es.path) == L10N_ERROR);
		allocations_before_failure = -1;
		assert(l10n_lookup("a").status == L10N_NOT_INITIALIZED);
		l10n_shutdown();
	}
	for (long fail = english_allocations; fail < english_allocations + 5; fail++) {
		allocations_before_failure = fail;
		assert(l10n_init(en.path, es.path) == L10N_OK);
		allocations_before_failure = -1;
		assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
		assert(l10n_lookup("a").status == L10N_OK);
		l10n_shutdown();
	}
	l10n_catalog_t oversized = {NULL, SIZE_MAX / 2 + 1, SIZE_MAX / 2 + 1};
	assert(!l10n_append(&oversized, "a", "One"));
	discard(&en);
	discard(&es);
}

static void test_diagnostics(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL, "a = One\nb = Two\nc = Three\n");
	fixture_t es = text_fixture("a = Uno\n");
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved = dup(STDERR_FILENO);
	assert(saved >= 0 && dup2(fileno(capture), STDERR_FILENO) >= 0);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	l10n_lookup("b");
	l10n_lookup("b");
	l10n_lookup("c");
	l10n_lookup("missing");
	l10n_lookup("missing");
	assert(l10n_lookup("a").status == L10N_OK);
	l10n_set_language(L10N_ENGLISH);
	l10n_lookup("missing");
	l10n_shutdown();
	assert(l10n_init(en.path, es.path) == L10N_OK);
	l10n_set_language(L10N_SPANISH);
	l10n_lookup("b");
	l10n_shutdown();
	fflush(stderr);
	assert(dup2(saved, STDERR_FILENO) >= 0);
	close(saved);
	rewind(capture);
	char output[2048] = {0};
	assert(fread(output, 1, sizeof(output) - 1, capture) > 0);
	size_t lines = 0;
	for (const char *p = output; *p; p++) if (*p == '\n') lines++;
	assert(lines == 5);
	assert(strstr(output, "missing translation; using English") != NULL);
	assert(strstr(output, "missing canonical English key") != NULL);
	fclose(capture);
	discard(&en);
	discard(&es);
}

static void test_diagnostic_limit(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL, "a = One\n");
	fixture_t es = text_fixture("a = Uno\n");
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved = dup(STDERR_FILENO);
	assert(saved >= 0 && dup2(fileno(capture), STDERR_FILENO) >= 0);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	for (int i = 0; i < 140; i++) {
		char key[32];
		snprintf(key, sizeof(key), "missing.key%d", i);
		assert(l10n_lookup(key).status == L10N_MISSING);
	}
	l10n_shutdown();
	fflush(stderr);
	assert(dup2(saved, STDERR_FILENO) >= 0);
	close(saved);
	rewind(capture);
	char line[256];
	size_t lines = 0, limits = 0;
	while (fgets(line, sizeof(line), capture) != NULL) {
		lines++;
		if (strstr(line, "diagnostic limit reached")) limits++;
	}
	assert(lines == 129 && limits == 1);
	fclose(capture);
	discard(&en);
	discard(&es);
}

static void test_required_key_missing_from_both(void)
{
	fixture_t en = catalog_fixture("data/locales/en.cfg", "message.ready", NULL);
	fixture_t es = catalog_fixture("data/locales/es.cfg", "message.ready", NULL);
	assert(!validate(en.path, es.path));
	discard(&en);
	discard(&es);
}

static void test_registry_validation(void)
{
	const char *names[L10N_KEY_COUNT];
	memcpy(names, l10n_keys, sizeof(names));
	FILE *output = tmpfile();
	assert(output != NULL);
	assert(l10n_validate_registry(names, L10N_KEY_COUNT, output));
	assert(!l10n_validate_registry(names, L10N_KEY_COUNT - 1, output));
	names[0] = "";
	assert(!l10n_validate_registry(names, L10N_KEY_COUNT, output));
	names[0] = NULL;
	assert(!l10n_validate_registry(names, L10N_KEY_COUNT, output));
	names[0] = names[1];
	assert(!l10n_validate_registry(names, L10N_KEY_COUNT, output));
	rewind(output);
	char text[1024] = {0};
	assert(fread(text, 1, sizeof(text) - 1, output) > 0);
	assert(strstr(text, "registry count") != NULL);
	assert(strstr(text, "invalid registered key") != NULL);
	assert(strstr(text, "duplicate registered key 'language.spanish'") != NULL);
	assert(fclose(output) == 0);
}

static void test_catalog_registry_cases(void)
{
	const struct {
		const char *omit_en, *omit_es, *extra_en, *extra_es;
		const char *expected_en, *expected_es;
	} cases[] = {
		{NULL, NULL, NULL, NULL, NULL, NULL},
		{"message.ready", NULL, NULL, NULL, "en missing registered key 'message.ready'", NULL},
		{NULL, "message.ready", NULL, NULL, NULL, "es missing registered key 'message.ready'"},
		{"message.ready", "message.ready", NULL, NULL,
		 "en missing registered key 'message.ready'", "es missing registered key 'message.ready'"},
		{NULL, NULL, "unknown.key = extra\n", NULL, "en unknown key 'unknown.key'", NULL},
		{NULL, NULL, NULL, "unknown.key = extra\n", NULL, "es unknown key 'unknown.key'"},
		{NULL, NULL, "unknown.key = extra\n", "unknown.key = extra\n",
		 "en unknown key 'unknown.key'", "es unknown key 'unknown.key'"}
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		fixture_t en = catalog_fixture("data/locales/en.cfg", cases[i].omit_en, cases[i].extra_en);
		fixture_t es = catalog_fixture("data/locales/es.cfg", cases[i].omit_es, cases[i].extra_es);
		FILE *output = tmpfile();
		assert(output != NULL);
		bool valid = l10n_validate_files(en.path, es.path, output);
		assert(valid == (i == 0));
		rewind(output);
		char text[2048] = {0};
		fread(text, 1, sizeof(text) - 1, output);
		if (cases[i].expected_en != NULL) assert(strstr(text, cases[i].expected_en) != NULL);
		if (cases[i].expected_es != NULL) assert(strstr(text, cases[i].expected_es) != NULL);
		assert(fclose(output) == 0);
		discard(&en);
		discard(&es);
	}
}

static void test_typed_lookup(void)
{
	const char *expected[] = {
		"language.english", "language.spanish", "menu.escape.fullscreen",
		"menu.escape.heading", "menu.escape.language", "menu.escape.quit",
		"menu.escape.resume", "menu.escape.windowed", "menu.language.heading",
		"menu.escape.settings", "menu.settings.heading",
		"menu.settings.tutorials_on", "menu.settings.tutorials_off",
		"message.ready", "message.click_anywhere",
		"dialog.instruction_feedback.heading",
		"navigation.back", "navigation.continue",
		"screen.title.prompt", "screen.player.heading",
		"screen.player.lore.executor", "screen.player.lore.operative",
		"screen.player.lore.handler", "screen.sector.heading",
		"screen.sector.label", "screen.sector.name.architecture",
		"screen.sector.name.jump_flow", "screen.sector.name.computation",
		"screen.sector.name.branching", "screen.sector.name.advanced",
		"screen.level.heading", "stage_button.reset", "dialog.reset.heading",
		"dialog.reset.question", "tutorial_review.show",
		"tutorial_review.previous", "tutorial_review.next",
		"tutorial_review.close", "common.no", "common.yes",
		"result.heading.completed", "result.heading.failed",
		"result.message.success", "result.message.input_buffer_empty",
		"result.message.register_uninitialized",
		"result.message.flag_uninitialized",
		"result.message.output_value_incorrect",
		"result.message.input_values_unprocessed",
		"result.message.code_limit_exceeded",
		"result.message.output_buffer_incomplete",
		"panel.registers.heading", "panel.immediates.heading",
		"panel.instructions.heading", "dialog.system_message.heading",
		"dialog.system_notice.heading", "dialog.system_warning.heading",
		"dialog.instruction.heading"
	};
	assert(sizeof(expected) / sizeof(expected[0]) == L10N_KEY_COUNT);
	assert(l10n_key_name((l10n_key_t)-1) == NULL);
	assert(l10n_key_name(L10N_KEY_COUNT) == NULL);
	assert(l10n_key_name((l10n_key_t)(L10N_KEY_COUNT + 1)) == NULL);
	assert(l10n_lookup_key((l10n_key_t)-1).status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup_key(L10N_KEY_COUNT).status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup_key((l10n_key_t)(L10N_KEY_COUNT + 1)).status == L10N_INVALID_ARGUMENT);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	for (int i = 0; i < L10N_KEY_COUNT; i++) {
		assert(strcmp(l10n_key_name((l10n_key_t)i), expected[i]) == 0);
		allocations_before_failure = 0;
		assert(l10n_lookup_key((l10n_key_t)i).status == L10N_OK);
		allocations_before_failure = -1;
	}
	assert(strcmp(l10n_lookup_key(L10N_KEY_MENU_ESCAPE_HEADING).text, "ESC MENU") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_DIALOG_RESET_HEADING).text,
	              "SYSTEM ALERT") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_DIALOG_RESET_QUESTION).text,
	              "Do you want to restart the current level?") == 0);
	assert(strcmp(l10n_lookup_key_for_language(
		L10N_ENGLISH, L10N_KEY_STAGE_BUTTON_RESET).text,
		"RESTART LEVEL") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_MESSAGE_HEADING).text, "SYSTEM MESSAGE") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_NOTICE_HEADING).text, "SYSTEM NOTICE") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_WARNING_HEADING).text, "SYSTEM WARNING") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_INSTRUCTION_HEADING).text, "INSTRUCTION") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING).text,
		"INSTRUCTION FEEDBACK") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_MESSAGE_CLICK_ANYWHERE).text,
	              "CLICK ANYWHERE") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_COMMON_NO).text, "NO") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_COMMON_YES).text, "YES") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_REGISTERS_HEADING).text,
	              "Registers") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_IMMEDIATES_HEADING).text,
	              "Immediates") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_INSTRUCTIONS_HEADING).text,
	              "Instructions") == 0);
	assert(l10n_lookup("panel.input_buffer.heading").status == L10N_MISSING);
	assert(l10n_lookup("panel.output_buffer.heading").status == L10N_MISSING);
	assert(l10n_lookup("InstructionsBegin").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("InstructionsEnd").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("RegistersBegin").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("RegistersEnd").status == L10N_INVALID_ARGUMENT);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	for (int i = 0; i < L10N_KEY_COUNT; i++) {
		assert(l10n_lookup_key((l10n_key_t)i).status == L10N_OK);
	}
	assert(strcmp(l10n_lookup_key(L10N_KEY_MENU_ESCAPE_HEADING).text, "MENÚ DE PAUSA") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_DIALOG_RESET_HEADING).text,
	              "ALERTA DEL SISTEMA") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_DIALOG_RESET_QUESTION).text,
	              "¿Deseas reiniciar el nivel actual?") == 0);
	assert(strcmp(l10n_lookup_key_for_language(
		L10N_SPANISH, L10N_KEY_STAGE_BUTTON_RESET).text,
		"REINICIAR NIVEL") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_MESSAGE_HEADING).text,
		"MENSAJE DEL SISTEMA") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_NOTICE_HEADING).text,
		"AVISO DEL SISTEMA") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_SYSTEM_WARNING_HEADING).text,
		"ADVERTENCIA DEL SISTEMA") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_INSTRUCTION_HEADING).text, "INSTRUCCIÓN") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING).text,
		"RETROALIMENTACIÓN") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_MESSAGE_CLICK_ANYWHERE).text,
	              "HAZ CLIC EN CUALQUIER LUGAR") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_COMMON_NO).text, "NO") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_COMMON_YES).text, "SÍ") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_REGISTERS_HEADING).text,
	              "Registros") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_IMMEDIATES_HEADING).text,
	              "Inmediatos") == 0);
	assert(strcmp(l10n_lookup_key(L10N_KEY_PANEL_INSTRUCTIONS_HEADING).text,
	              "Instrucciones") == 0);
	assert(l10n_lookup("panel.input_buffer.heading").status == L10N_MISSING);
	assert(l10n_lookup("panel.output_buffer.heading").status == L10N_MISSING);
	assert(l10n_lookup("InstructionsBegin").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("InstructionsEnd").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("RegistersBegin").status == L10N_INVALID_ARGUMENT);
	assert(l10n_lookup("RegistersEnd").status == L10N_INVALID_ARGUMENT);
	assert(strcmp(l10n_lookup_key_for_language(
		L10N_ENGLISH, L10N_KEY_NAVIGATION_CONTINUE).text, "CONTINUE") == 0);
	assert(strcmp(l10n_lookup_key_for_language(
		L10N_SPANISH, L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE).text,
		"INTRODUCCIÓN A LA ARQUITECTURA") == 0);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(l10n_sector_name_key(0) == L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE);
	assert(l10n_sector_name_key(1) == L10N_KEY_SCREEN_SECTOR_NAME_JUMP_FLOW);
	assert(l10n_sector_name_key(2) == L10N_KEY_SCREEN_SECTOR_NAME_COMPUTATION);
	assert(l10n_sector_name_key(3) == L10N_KEY_SCREEN_SECTOR_NAME_BRANCHING);
	assert(l10n_sector_name_key(4) == L10N_KEY_SCREEN_SECTOR_NAME_ADVANCED);
	assert(l10n_sector_name_key(5) == L10N_KEY_COUNT);
	l10n_shutdown();

	fixture_t en = catalog_fixture("data/locales/en.cfg", NULL, NULL);
	fixture_t es = catalog_fixture("data/locales/es.cfg", "message.ready", NULL);
	FILE *capture = tmpfile();
	assert(capture != NULL);
	fflush(stderr);
	int saved = dup(STDERR_FILENO);
	assert(saved >= 0 && dup2(fileno(capture), STDERR_FILENO) >= 0);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	l10n_result_t explicit_spanish = l10n_lookup_key_for_language(
		L10N_SPANISH, L10N_KEY_MESSAGE_READY);
	assert(explicit_spanish.status == L10N_FALLBACK);
	assert(l10n_lookup_key_for_language(
		L10N_SPANISH, L10N_KEY_DIALOG_INSTRUCTION_HEADING).status ==
		L10N_OK);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	allocations_before_failure = 0;
	l10n_result_t result = l10n_lookup_key(L10N_KEY_MESSAGE_READY);
	assert(result.status == L10N_FALLBACK && strcmp(result.text, "System ready") == 0);
	assert(l10n_lookup("message.ready").status == L10N_FALLBACK);
	assert(l10n_lookup_key(L10N_KEY_NAVIGATION_BACK).status == L10N_OK);
	assert(l10n_lookup("navigation.back").status == L10N_OK);
	assert(l10n_lookup("future.data").status == L10N_MISSING);
	assert(l10n_lookup("future.data").status == L10N_MISSING);
	allocations_before_failure = -1;
	l10n_shutdown();
	fflush(stderr);
	assert(dup2(saved, STDERR_FILENO) >= 0);
	assert(close(saved) == 0);
	rewind(capture);
	char line[256];
	size_t lines = 0;
	while (fgets(line, sizeof(line), capture) != NULL) lines++;
	assert(lines == 2);
	assert(fclose(capture) == 0);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	assert(l10n_lookup_key(L10N_KEY_MESSAGE_READY).status == L10N_OK);
	l10n_shutdown();
	discard(&en);
	discard(&es);

	en = catalog_fixture("data/locales/en.cfg", NULL, NULL);
	es = catalog_fixture(
		"data/locales/es.cfg", "dialog.instruction.heading", NULL);
	assert(l10n_init(en.path, es.path) == L10N_OK);
	l10n_result_t header_fallback = l10n_lookup_key_for_language(
		L10N_SPANISH, L10N_KEY_DIALOG_INSTRUCTION_HEADING);
	assert(header_fallback.status == L10N_FALLBACK);
	assert(strcmp(header_fallback.text, "INSTRUCTION") == 0);
	l10n_shutdown();
	discard(&en);
	discard(&es);
}

static void test_revision_contract(void)
{
	assert(l10n_revision() == 0);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(l10n_revision() == 1);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == 1);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() == 2);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() == 2);
	assert(l10n_set_language((l10n_language_t)99) == L10N_INVALID_ARGUMENT);
	assert(l10n_revision() == 2);

	l10n_state.revision = UINT64_MAX;
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == 1);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() == 2);
	l10n_shutdown();
	assert(l10n_revision() == 0);

	assert(l10n_init("data/locales/en.cfg",
	                 "/nonexistent/assembly-language-catalog.cfg") == L10N_OK);
	assert(l10n_revision() == 1);
	assert(l10n_set_language(L10N_SPANISH) == L10N_UNAVAILABLE);
	assert(l10n_revision() == 1);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == 1);
	l10n_shutdown();
	assert(l10n_revision() == 0);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(l10n_revision() == 1);
	l10n_shutdown();
}

int main(void)
{
	test_incomplete_english_init();
	test_english_registry_initialization();
	test_required_key_missing_from_both();
	test_registry_validation();
	test_catalog_registry_cases();
	test_typed_lookup();
	test_revision_contract();
	test_lifecycle_and_lookup();
	test_parser();
	test_parity_and_unavailable();
	test_allocation_failures();
	test_diagnostics();
	test_diagnostic_limit();
	assert(validate("data/locales/en.cfg", "data/locales/es.cfg"));
	return 0;
}
