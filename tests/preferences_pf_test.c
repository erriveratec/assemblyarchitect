#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "localization_l10n.h"
#include "storage/preferences_pf.h"

static char test_directory[] = "/tmp/assembly-preferences-test.XXXXXX";
static char preference_path[512];
static char missing_path[512];

static void write_fixture(const char *contents, size_t length)
{
	FILE *file = fopen(preference_path, "wb");
	assert(file != NULL);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static void assert_saved_code(const char *code)
{
	char expected[32];
	int length = snprintf(expected, sizeof(expected), "language = %s\n", code);
	assert(length > 0 && (size_t)length < sizeof(expected));

	FILE *file = fopen(preference_path, "rb");
	assert(file != NULL);
	char actual[32];
	size_t count = fread(actual, 1, sizeof(actual), file);
	assert(!ferror(file));
	assert(fclose(file) == 0);
	assert(count == (size_t)length);
	assert(memcmp(actual, expected, count) == 0);
}

static void test_parser(void)
{
	l10n_language_t language = L10N_SPANISH;
	assert(pf_load_language(missing_path, &language) == PF_MISSING);
	assert(language == L10N_SPANISH);

	write_fixture("  language \t= \ten  \r\n", 21);
	assert(pf_load_language(preference_path, &language) == PF_OK);
	assert(language == L10N_ENGLISH);

	write_fixture("language = es", strlen("language = es"));
	assert(pf_load_language(preference_path, &language) == PF_OK);
	assert(language == L10N_SPANISH);

	static const char *const invalid_fixtures[] = {
		"",
		"# no language\n",
		"other = es\n",
		"language = \n",
		"language = english\n",
		"language = 0\n",
		"language = fr\n",
		"language = es\nlanguage = es\n",
		"language = en\nlanguage = es\n",
		"language = es=extra\n"
	};
	for (size_t index = 0;
	     index < sizeof(invalid_fixtures) / sizeof(invalid_fixtures[0]);
	     index++) {
		const char *fixture = invalid_fixtures[index];
		write_fixture(fixture, strlen(fixture));
		pf_status_t status = pf_load_language(preference_path, &language);
		bool unsupported = index >= 4 && index <= 6;
		assert(status == (unsupported ? PF_UNSUPPORTED_LANGUAGE : PF_INVALID));
	}

	char overlong[140];
	memset(overlong, 'x', sizeof(overlong));
	write_fixture(overlong, sizeof(overlong));
	assert(pf_load_language(preference_path, &language) == PF_INVALID);

	static const char nul_fixture[] = "language = es\0\n";
	write_fixture(nul_fixture, sizeof(nul_fixture) - 1);
	assert(pf_load_language(preference_path, &language) == PF_INVALID);
}

static void test_atomic_storage(void)
{
	assert(pf_save_language(preference_path, L10N_SPANISH) == PF_OK);
	assert_saved_code("es");
	assert(pf_save_language(preference_path, L10N_ENGLISH) == PF_OK);
	assert_saved_code("en");
	assert(pf_save_language(preference_path, (l10n_language_t)99) ==
	       PF_INVALID_ARGUMENT);

	assert(pf_save_language(missing_path, L10N_SPANISH) == PF_IO_ERROR);

#if defined(PREFERENCES_TESTING)
	assert(pf_save_language(preference_path, L10N_SPANISH) == PF_OK);
	pf_test_fail_replace(true);
	assert(pf_save_language(preference_path, L10N_ENGLISH) == PF_IO_ERROR);
	pf_test_fail_replace(false);
	l10n_language_t language = L10N_ENGLISH;
	assert(pf_load_language(preference_path, &language) == PF_OK);
	assert(language == L10N_SPANISH);
	assert_saved_code("es");
#endif
}

static void test_restart_restoration(void)
{
	remove(preference_path);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(l10n_revision() == 1);
	assert(pf_load_language(preference_path, &(l10n_language_t){0}) ==
	       PF_MISSING);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() == 2);
	assert(pf_save_language(preference_path, L10N_SPANISH) == PF_OK);
	l10n_shutdown();

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	l10n_language_t preferred = L10N_ENGLISH;
	assert(pf_load_language(preference_path, &preferred) == PF_OK);
	assert(preferred == L10N_SPANISH);
	assert(l10n_set_language(preferred) == L10N_OK);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(l10n_revision() == 2);
	assert(strcmp(l10n_lookup_key(L10N_KEY_LANGUAGE_SPANISH).text,
	              "ESPAÑOL") == 0);
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(pf_save_language(preference_path, L10N_ENGLISH) == PF_OK);
	l10n_shutdown();

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	preferred = L10N_SPANISH;
	assert(pf_load_language(preference_path, &preferred) == PF_OK);
	assert(preferred == L10N_ENGLISH);
	assert(l10n_set_language(preferred) == L10N_OK);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(l10n_revision() == 1);
	assert(strcmp(l10n_lookup_key(L10N_KEY_LANGUAGE_ENGLISH).text,
	              "ENGLISH") == 0);
	l10n_shutdown();
}

static void test_unavailable_catalog_preserves_preference(void)
{
	assert(pf_save_language(preference_path, L10N_SPANISH) == PF_OK);
	assert(l10n_init("data/locales/en.cfg",
	                 "/nonexistent/assembly-preferences-es.cfg") == L10N_OK);
	l10n_language_t preferred = L10N_ENGLISH;
	assert(pf_load_language(preference_path, &preferred) == PF_OK);
	assert(preferred == L10N_SPANISH);
	assert(l10n_set_language(preferred) == L10N_UNAVAILABLE);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_saved_code("es");
	l10n_shutdown();

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(pf_load_language(preference_path, &preferred) == PF_OK);
	assert(l10n_set_language(preferred) == L10N_OK);
	assert(l10n_current_language() == L10N_SPANISH);
	l10n_shutdown();
}

int main(void)
{
	assert(mkdtemp(test_directory) != NULL);
	int path_length = snprintf(preference_path, sizeof(preference_path),
	                           "%s/preferences.cfg", test_directory);
	assert(path_length > 0 && (size_t)path_length < sizeof(preference_path));
	path_length = snprintf(missing_path, sizeof(missing_path),
	                       "%s/missing/preferences.cfg", test_directory);
	assert(path_length > 0 && (size_t)path_length < sizeof(missing_path));

	test_parser();
	test_atomic_storage();
	test_restart_restoration();
	test_unavailable_catalog_preserves_preference();

	remove(preference_path);
	assert(rmdir(test_directory) == 0);
	puts("preferences persistence tests passed");
	return 0;
}
