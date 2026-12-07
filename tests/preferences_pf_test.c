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

static void write_fixture(const char *contents)
{
	FILE *file = fopen(preference_path, "wb");
	assert(file != NULL);
	size_t length = strlen(contents);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static void assert_saved(const char *expected)
{
	FILE *file = fopen(preference_path, "rb");
	assert(file != NULL);
	char actual[64];
	size_t count = fread(actual, 1, sizeof(actual), file);
	assert(!ferror(file));
	assert(fclose(file) == 0);
	assert(count == strlen(expected));
	assert(memcmp(actual, expected, count) == 0);
}

static void test_parser(void)
{
	pf_preferences_t preferences = {
		.language = L10N_SPANISH,
		.tutorials_enabled = false
	};
	pf_default_preferences(&preferences);
	assert(preferences.language == L10N_ENGLISH);
	assert(preferences.tutorials_enabled);
	assert(pf_load_preferences(missing_path, &preferences) == PF_MISSING);
	assert(preferences.language == L10N_ENGLISH);
	assert(preferences.tutorials_enabled);

	write_fixture("  language \t= \ten  \r\n");
	assert(pf_load_preferences(preference_path, &preferences) == PF_OK);
	assert(preferences.language == L10N_ENGLISH);
	assert(preferences.tutorials_enabled);

	write_fixture("language = es");
	assert(pf_load_preferences(preference_path, &preferences) == PF_OK);
	assert(preferences.language == L10N_SPANISH);
	assert(preferences.tutorials_enabled);

	write_fixture("language = en\ntutorials = disabled\n");
	assert(pf_load_preferences(preference_path, &preferences) == PF_OK);
	assert(preferences.language == L10N_ENGLISH);
	assert(!preferences.tutorials_enabled);
	write_fixture("tutorials = enabled\nlanguage = es\n");
	assert(pf_load_preferences(preference_path, &preferences) == PF_OK);
	assert(preferences.language == L10N_SPANISH);
	assert(preferences.tutorials_enabled);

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
		"language = es=extra\n",
		"language = en\ntutorials = maybe\n",
		"language = en\ntutorials =\n",
		"language = en\ntutorials = enabled\ntutorials = disabled\n",
		"language = en\nother = value\n"
	};
	for (size_t index = 0;
	     index < sizeof(invalid_fixtures) / sizeof(invalid_fixtures[0]);
	     index++) {
		write_fixture(invalid_fixtures[index]);
		pf_preferences_t unchanged = {
			.language = L10N_SPANISH,
			.tutorials_enabled = false
		};
		pf_status_t status = pf_load_preferences(preference_path, &unchanged);
		assert(status == (index >= 4 && index <= 6 ?
		                 PF_UNSUPPORTED_LANGUAGE : PF_INVALID));
		assert(unchanged.language == L10N_SPANISH);
		assert(!unchanged.tutorials_enabled);
	}

	char overlong[140];
	memset(overlong, 'x', sizeof(overlong));
	FILE *file = fopen(preference_path, "wb");
	assert(file != NULL);
	assert(fwrite(overlong, 1, sizeof(overlong), file) == sizeof(overlong));
	assert(fclose(file) == 0);
	assert(pf_load_preferences(preference_path, &preferences) == PF_INVALID);

	static const char nul_fixture[] = "language = es\0\n";
	file = fopen(preference_path, "wb");
	assert(file != NULL);
	assert(fwrite(nul_fixture, 1, sizeof(nul_fixture) - 1, file) ==
	       sizeof(nul_fixture) - 1);
	assert(fclose(file) == 0);
	assert(pf_load_preferences(preference_path, &preferences) == PF_INVALID);
}

static void test_atomic_storage(void)
{
	pf_preferences_t preferences = {
		.language = L10N_SPANISH,
		.tutorials_enabled = true
	};
	assert(pf_save_preferences(preference_path, &preferences) == PF_OK);
	assert_saved("language = es\n");

	preferences.language = L10N_ENGLISH;
	assert(pf_save_preferences(preference_path, &preferences) == PF_OK);
	assert_saved("language = en\n");
	preferences.tutorials_enabled = false;
	assert(pf_save_preferences(preference_path, &preferences) == PF_OK);
	assert_saved("language = en\ntutorials = disabled\n");

	assert(pf_save_preferences(preference_path, NULL) == PF_INVALID_ARGUMENT);
	preferences.language = (l10n_language_t)99;
	assert(pf_save_preferences(preference_path, &preferences) ==
	       PF_INVALID_ARGUMENT);
	preferences.language = L10N_SPANISH;
	assert(pf_save_preferences(missing_path, &preferences) == PF_IO_ERROR);

#if defined(PREFERENCES_TESTING)
	assert(pf_save_preferences(preference_path, &preferences) == PF_OK);
	assert_saved("language = es\ntutorials = disabled\n");
	pf_test_fail_replace(true);
	preferences.language = L10N_ENGLISH;
	preferences.tutorials_enabled = true;
	assert(pf_save_preferences(preference_path, &preferences) == PF_IO_ERROR);
	pf_test_fail_replace(false);
	pf_preferences_t loaded;
	assert(pf_load_preferences(preference_path, &loaded) == PF_OK);
	assert(loaded.language == L10N_SPANISH);
	assert(!loaded.tutorials_enabled);
	assert_saved("language = es\ntutorials = disabled\n");
#endif

	assert(pf_load_preferences(NULL, &preferences) == PF_INVALID_ARGUMENT);
	assert(pf_load_preferences("", &preferences) == PF_INVALID_ARGUMENT);
}

static void test_restart_restoration(void)
{
	remove(preference_path);
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(l10n_revision() == 1);
	assert(pf_load_preferences(preference_path,
	                           &(pf_preferences_t){0}) == PF_MISSING);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() == 2);
	pf_preferences_t preferences = {
		.language = L10N_SPANISH,
		.tutorials_enabled = false
	};
	assert(pf_save_preferences(preference_path, &preferences) == PF_OK);
	l10n_shutdown();

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") ==
	       L10N_OK);
	pf_default_preferences(&preferences);
	assert(pf_load_preferences(preference_path, &preferences) == PF_OK);
	assert(preferences.language == L10N_SPANISH);
	assert(!preferences.tutorials_enabled);
	assert(l10n_set_language(preferences.language) == L10N_OK);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(l10n_revision() == 2);
	assert(strcmp(l10n_lookup_key(L10N_KEY_LANGUAGE_SPANISH).text,
	              "ESPAÑOL") == 0);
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

	remove(preference_path);
	assert(rmdir(test_directory) == 0);
	puts("preferences persistence tests passed");
	return 0;
}
