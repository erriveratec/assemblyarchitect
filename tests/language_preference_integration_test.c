#include <assert.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL.h>
#include <SDL_ttf.h>

#include "aux.h"
#include "code_window_cw.h"
#include "dimensions_dm.h"
#include "draw_dw.h"
#include "file_fl.h"
#include "level_text_lt.h"
#include "levels_lv.h"
#include "localization_l10n.h"
#include "media/audio_au.h"
#include "mouse_ms.h"
#include "sdl_config.h"
#include "stage_buttons_sb.h"
#include "stages.h"
#include "storage/preferences_pf.h"
#include "tutorial_tr.h"
#include "storage/save_sv.h"
#include "test_production_font.h"
#include "ui/button_bt.h"
#include "ui/escape_menu_em.h"
#include "ui/reset_menu_rm.h"
#include "ui/screens/screen_common_sc.h"

enum { SNAPSHOT_CAPACITY = 16384 };

typedef struct file_snapshot_t {
	char bytes[SNAPSHOT_CAPACITY];
	size_t length;
} file_snapshot_t;

static char fixture_root[] = "/tmp/assembly-language-integration.XXXXXX";
static char preference_path[512];
static char data_directory[512];
static char save_directory[512];
static char save_paths[3][512];
static bool resolution_fails;
static bool spanish_unavailable;
static unsigned int resolution_calls;
static unsigned int startup_path_logs;
static unsigned int retry_path_logs;
static unsigned int save_failure_logs;
static bool first_menu_text_pending;
static char first_menu_text[128];
static l10n_language_t first_menu_language;
static uint64_t first_menu_revision;
static l10n_language_t first_level_text_language;
static uint64_t first_level_text_revision;
static bool missing_save_at_level_text_init;
static unsigned int level_text_init_calls;
static l10n_language_t expected_start_language;
static uint64_t expected_start_revision;
static bool expected_start_tutorials_enabled = true;
static bool startup_preference_expected_missing;
static void (*startup_action)(void);
static file_snapshot_t startup_preference;
static struct stat startup_preference_stat;
static SDL_LogOutputFunction original_log;
static void *original_log_context;

static void snapshot_file(const char *path, file_snapshot_t *snapshot);
static void assert_file_unchanged(const char *path,
                                  const file_snapshot_t *before);

static void test_log(void *context, int category, SDL_LogPriority priority,
                     const char *message)
{
	(void)context;
	if (strstr(message, "Could not resolve the writable preferences path")) {
		startup_path_logs++;
	}
	if (strstr(message, "writable preference path could not be resolved")) {
		retry_path_logs++;
	}
	if (strstr(message, "preferences could not be saved")) {
		save_failure_logs++;
	}
	original_log(original_log_context, category, priority, message);
}

static bool test_user_data_path(char *out, size_t out_size,
                                const char *relative)
{
	assert(strcmp(relative, PF_PREFERENCE_FILENAME) == 0);
	resolution_calls++;
	if (resolution_fails) {
		if (out_size > 0) out[0] = '\0';
		return false;
	}
	int length = snprintf(out, out_size, "%s", preference_path);
	assert(length >= 0 && (size_t)length < out_size);
	return true;
}

static texture_t *test_menu_text(const char *text, SDL_Color color)
{
	if (first_menu_text_pending) {
		int length = snprintf(first_menu_text, sizeof(first_menu_text), "%s",
		                      text);
		assert(length >= 0 && (size_t)length < sizeof(first_menu_text));
		first_menu_language = l10n_current_language();
		first_menu_revision = l10n_revision();
		first_menu_text_pending = false;
	}
	return dw_create_text_tex(text, color);
}

#define ax_get_user_data_path test_user_data_path
#define dw_create_text_tex test_menu_text
#include "../source/ui/escape_menu_em.c"
#undef dw_create_text_tex
#undef ax_get_user_data_path

static void test_save_resource_path(char *out, size_t out_size,
                                    const char *relative)
{
	assert(strncmp(relative, "data/saves", strlen("data/saves")) == 0);
	int length = snprintf(out, out_size, "%s/%s", fixture_root, relative);
	assert(length >= 0 && (size_t)length < out_size);
}

#define ax_get_resource_path test_save_resource_path
#include "../source/storage/save_sv.c"
#undef ax_get_resource_path

#define SDL_GetTicks64() ((Uint64)0)
#define sc_fx_init(fx, time) ((void)(fx), (void)(time))
#define sc_fx_update_render(fx, time) ((void)(fx), (void)(time))
#define sc_fx_destroy(fx) ((void)(fx))
#define sb_draw_ret_btn() ((void)0)
#define sb_chck_rel_ret_btn() false
#include "../source/ui/screens/select_player_sp.c"
#undef sb_chck_rel_ret_btn
#undef sb_draw_ret_btn
#undef sc_fx_destroy
#undef sc_fx_update_render
#undef sc_fx_init
#undef SDL_GetTicks64

static int test_init_sdl(int width, int height, int argc, char *args[])
{
	(void)argc;
	(void)args;
	assert(width == dm_get_logical_width());
	assert(height == dm_get_logical_height());
	assert(g_screen != NULL && g_renderer != NULL && g_font != NULL);
	return SUCCESS;
}

static bool test_init_audio(void)
{
	return true;
}

static void test_load_audio(void)
{
}

static int test_load_media(void)
{
	return SUCCESS;
}

static void test_resource_path(char *out, size_t out_size,
                               const char *relative)
{
	if (spanish_unavailable &&
	    strcmp(relative, "data/locales/es.cfg") == 0) {
		int length = snprintf(out, out_size, "%s/missing-es.cfg",
		                      fixture_root);
		assert(length >= 0 && (size_t)length < out_size);
		return;
	}
	ax_get_resource_path(out, out_size, relative);
}

static bool test_level_text_init(const char *path)
{
	level_text_init_calls++;
	first_level_text_language = l10n_current_language();
	first_level_text_revision = l10n_revision();
	missing_save_at_level_text_init = access(save_paths[0], F_OK) != 0;
	return lt_init(path);
}

static bool test_after_initial_menu(void)
{
	const char *heading = expected_start_language == L10N_SPANISH ?
		"MENÚ DE PAUSA" : "ESC MENU";
	assert(level_text_init_calls == 1);
	assert(first_level_text_language == expected_start_language);
	assert(first_level_text_revision == expected_start_revision);
	assert(!first_menu_text_pending);
	assert(first_menu_language == expected_start_language);
	assert(first_menu_revision == expected_start_revision);
	assert(strcmp(first_menu_text, heading) == 0);
	assert(l10n_current_language() == expected_start_language);
	assert(l10n_revision() == expected_start_revision);
	assert(tr_are_tutorials_enabled() == expected_start_tutorials_enabled);
	if (startup_preference_expected_missing) {
		assert(access(preference_path, F_OK) != 0);
	} else {
		struct stat current_preference_stat;
		assert(stat(preference_path, &current_preference_stat) == 0);
		assert(current_preference_stat.st_ino == startup_preference_stat.st_ino);
		assert_file_unchanged(preference_path, &startup_preference);
	}
	if (startup_action != NULL) startup_action();
	return false;
}

#define main integration_application_main
#define init_sdl test_init_sdl
#define au_init_audio test_init_audio
#define au_load_audio_media test_load_audio
#define load_media test_load_media
#define ax_get_user_data_path test_user_data_path
#define ax_get_resource_path test_resource_path
#define lt_init test_level_text_init
#define rm_init_rst_menu test_after_initial_menu
#include "../source/main.c"
#undef rm_init_rst_menu
#undef lt_init
#undef ax_get_resource_path
#undef ax_get_user_data_path
#undef load_media
#undef au_load_audio_media
#undef au_init_audio
#undef init_sdl
#undef main

static void snapshot_file(const char *path, file_snapshot_t *snapshot)
{
	FILE *file = fopen(path, "rb");
	assert(file != NULL);
	snapshot->length = fread(snapshot->bytes, 1, sizeof(snapshot->bytes), file);
	assert(!ferror(file));
	assert(snapshot->length < sizeof(snapshot->bytes));
	snapshot->bytes[snapshot->length] = '\0';
	assert(feof(file));
	assert(fclose(file) == 0);
}

static bool snapshots_equal(const file_snapshot_t *first,
                            const file_snapshot_t *second)
{
	return first->length == second->length &&
	       memcmp(first->bytes, second->bytes, first->length) == 0;
}

static void assert_file_unchanged(const char *path,
                                  const file_snapshot_t *before)
{
	file_snapshot_t after;
	snapshot_file(path, &after);
	assert(snapshots_equal(before, &after));
}

static void snapshot_saves(file_snapshot_t snapshots[3])
{
	for (size_t index = 0; index < 3; index++) {
		snapshot_file(save_paths[index], &snapshots[index]);
	}
}

static void assert_saves_unchanged(const file_snapshot_t snapshots[3])
{
	for (size_t index = 0; index < 3; index++) {
		assert_file_unchanged(save_paths[index], &snapshots[index]);
	}
}

static void write_preference(const char *contents)
{
	FILE *file = fopen(preference_path, "wb");
	assert(file != NULL);
	size_t length = strlen(contents);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static void write_save_contents(const char *path, const char *contents)
{
	FILE *file = fopen(path, "wb");
	assert(file != NULL);
	size_t length = strlen(contents);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static void write_save_snapshot(const char *path,
                                const file_snapshot_t *snapshot)
{
	FILE *file = fopen(path, "wb");
	assert(file != NULL);
	assert(fwrite(snapshot->bytes, 1, snapshot->length, file) ==
	       snapshot->length);
	assert(fclose(file) == 0);
}

static void assert_save_temporary_files_removed(void)
{
	for (size_t index = 0; index < 3; index++) {
		char temporary_path[544];
		int length = snprintf(temporary_path, sizeof(temporary_path),
		                      "%s.tmp", save_paths[index]);
		assert(length > 0 && (size_t)length < sizeof(temporary_path));
		assert(access(temporary_path, F_OK) != 0);
	}
}

static void assert_file_identity_unchanged(const char *path,
                                           const struct stat *before)
{
	struct stat after;
	assert(stat(path, &after) == 0);
	assert(before->st_dev == after.st_dev);
	assert(before->st_ino == after.st_ino);
}

static void assert_snapshot_level_unlocked(const file_snapshot_t *snapshot,
                                          int level_id)
{
	char header[32];
	int length = snprintf(header, sizeof(header), "[level %02d]\n", level_id);
	assert(length > 0 && (size_t)length < sizeof(header));
	const char *section = strstr(snapshot->bytes, header);
	assert(section != NULL);
	assert(strncmp(section + length, "unlocked = true\n",
	               strlen("unlocked = true\n")) == 0);
}

static void assert_preference(const char *contents)
{
	file_snapshot_t snapshot;
	snapshot_file(preference_path, &snapshot);
	size_t length = strlen(contents);
	assert(snapshot.length == length);
	assert(memcmp(snapshot.bytes, contents, length) == 0);
}

static void assert_no_preference_temporary_files(void)
{
	DIR *directory = opendir(fixture_root);
	assert(directory != NULL);
	struct dirent *entry;
	while ((entry = readdir(directory)) != NULL) {
		assert(strncmp(entry->d_name, "preferences.cfg.tmp.",
		               strlen("preferences.cfg.tmp.")) != 0);
	}
	assert(closedir(directory) == 0);
}

static void inject_release(SDL_Rect rect)
{
	ms_reset_mouse_values();
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONUP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_RELEASED;
	event.button.x = rect.x + rect.w / 2;
	event.button.y = rect.y + rect.h / 2;
	ms_mouse_button_handler(event);
}

static void click_menu(EscapeMenuButton button)
{
	inject_release(em_get_button_rect(button));
	assert(em_update_escape_menu(true) == ESC_MENU_NONE);
	ms_reset_mouse_values();
}

static void select_language(l10n_language_t language)
{
	if (!em_get_escape_state()) em_toggle_escape_menu();
	if (em_get_menu_view() == ESC_MENU_VIEW_MAIN) {
		click_menu(EM_BUTTON_SETTINGS);
	}
	if (em_get_menu_view() == ESC_MENU_VIEW_SETTINGS) {
		click_menu(EM_BUTTON_LANGUAGE);
	}
	assert(em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE);
	click_menu(language == L10N_SPANISH ? EM_BUTTON_LANGUAGE_SPANISH :
	           EM_BUTTON_LANGUAGE_ENGLISH);
}

static void close_menu(void)
{
	if (em_get_escape_state() &&
	    em_get_menu_view() == ESC_MENU_VIEW_LANGUAGE) {
		assert(em_handle_escape_key());
	}
	if (em_get_escape_state() &&
	    em_get_menu_view() == ESC_MENU_VIEW_SETTINGS) {
		assert(em_handle_escape_key());
	}
	if (em_get_escape_state()) assert(em_handle_escape_key());
	assert(!em_get_escape_state());
}

static void select_profile(int player_id)
{
	close_menu();
	SDL_Rect rect = player_id == FL_PLAYER_1 ? get_p1_button_box() :
	                player_id == FL_PLAYER_2 ? get_p2_button_box() :
	                get_p3_button_box();
	inject_release(rect);
	assert(sp_stage_select_player() == LV_SELECT_SECTOR);
	assert(g_player == player_id);
	ms_reset_mouse_values();
}

static void run_startup(l10n_language_t language, uint64_t revision,
                        void (*action)(void))
{
	assert(l10n_revision() == 0);
	assert(!g_escape_menu_state.initialized);
	g_player = FL_NO_PLAYER;
	ms_reset_mouse_values();
	expected_start_language = language;
	expected_start_revision = revision;
	startup_action = action;
	first_menu_text_pending = true;
	first_menu_text[0] = '\0';
	level_text_init_calls = 0;
	missing_save_at_level_text_init = false;
	resolution_calls = 0;
	startup_path_logs = 0;
	retry_path_logs = 0;
	save_failure_logs = 0;
	if (!startup_preference_expected_missing) {
		snapshot_file(preference_path, &startup_preference);
		assert(stat(preference_path, &startup_preference_stat) == 0);
	}
	assert(integration_application_main(0, NULL) == FAIL);
	assert(l10n_revision() == 0);
	assert(!g_escape_menu_state.initialized);
	lt_level_text_t text;
	assert(!lt_get(0, L10N_ENGLISH, &text));
	assert_no_preference_temporary_files();
}

static void check_missing_save_and_select_english(void)
{
	assert(missing_save_at_level_text_init);
	assert(access(save_paths[0], F_OK) == 0);
	assert_preference("language = es\n");
	file_snapshot_t saves[3];
	snapshot_saves(saves);
	select_language(L10N_ENGLISH);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_preference("language = en\n");
	assert_saves_unchanged(saves);
}

static void select_spanish_before_restart(void)
{
	file_snapshot_t saves[3];
	snapshot_saves(saves);
	select_language(L10N_SPANISH);
	assert(l10n_current_language() == L10N_SPANISH);
	assert_preference("language = es\n");
	assert_saves_unchanged(saves);
}

static void check_profiles_and_select_english(void)
{
	file_snapshot_t preference;
	file_snapshot_t saves[3];
	snapshot_file(preference_path, &preference);
	snapshot_saves(saves);
	uint64_t revision = l10n_revision();
	select_profile(FL_PLAYER_1);
	select_profile(FL_PLAYER_2);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(l10n_revision() == revision);
	assert_file_unchanged(preference_path, &preference);
	assert_saves_unchanged(saves);

	cw_create_code_list();
	fl_save_level(g_player, LV_LEVEL_1);
	file_snapshot_t updated_save;
	snapshot_file(save_paths[1], &updated_save);
	assert(!snapshots_equal(&saves[1], &updated_save));
	assert_snapshot_level_unlocked(&updated_save, LV_LEVEL_1);
	assert_file_unchanged(preference_path, &preference);
	assert_file_unchanged(save_paths[0], &saves[0]);
	assert_file_unchanged(save_paths[2], &saves[2]);
	assert_save_temporary_files_removed();

	file_snapshot_t unlocked_save_before;
	snapshot_file(save_paths[1], &unlocked_save_before);
	sv_unlock_level(FL_PLAYER_2, LV_LEVEL_2);
	file_snapshot_t unlocked_save;
	snapshot_file(save_paths[1], &unlocked_save);
	assert(!snapshots_equal(&unlocked_save_before, &unlocked_save));
	assert_snapshot_level_unlocked(&unlocked_save, LV_LEVEL_2);
	assert_save_temporary_files_removed();

	static const char truncated_save[] =
		"# Assembly Architect save format v1\n"
		"[player]\nid = 2\n\n"
		"[level 01]\nunlocked = false\ncode_begin\nMOV rax, rax\n";
	write_save_contents(save_paths[1], truncated_save);
	file_snapshot_t malformed_save;
	snapshot_file(save_paths[1], &malformed_save);
	struct stat malformed_stat;
	assert(stat(save_paths[1], &malformed_stat) == 0);
	sv_save_level_code(FL_PLAYER_2, LV_LEVEL_1);
	assert_file_unchanged(save_paths[1], &malformed_save);
	assert_file_identity_unchanged(save_paths[1], &malformed_stat);
	assert_save_temporary_files_removed();

	sv_unlock_level(FL_PLAYER_2, LV_LEVEL_1);
	assert_file_unchanged(save_paths[1], &malformed_save);
	assert_file_identity_unchanged(save_paths[1], &malformed_stat);
	assert_save_temporary_files_removed();

	static const char missing_level_save[] =
		"# Assembly Architect save format v1\n"
		"[player]\nid = 2\n\n"
		"[level 00]\nunlocked = true\ncode_begin\ncode_end\n";
	write_save_contents(save_paths[1], missing_level_save);
	file_snapshot_t missing_level;
	snapshot_file(save_paths[1], &missing_level);
	struct stat missing_level_stat;
	assert(stat(save_paths[1], &missing_level_stat) == 0);
	sv_unlock_level(FL_PLAYER_2, LV_LEVEL_1);
	assert_file_unchanged(save_paths[1], &missing_level);
	assert_file_identity_unchanged(save_paths[1], &missing_level_stat);
	assert_save_temporary_files_removed();

	write_save_snapshot(save_paths[1], &unlocked_save);
	cw_destroy_code_window_assets();

	snapshot_saves(saves);
	select_language(L10N_ENGLISH);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert_preference("language = en\n");
	assert_saves_unchanged(saves);
}

static void check_recovery_and_failed_replace(void)
{
	assert(startup_path_logs == 1 && resolution_calls == 1);
	assert_preference("language = es\n");
	select_language(L10N_SPANISH);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(l10n_revision() == 2);
	assert(retry_path_logs == 1 && resolution_calls == 2);
	assert_preference("language = es\n");

	em_render_escape_menu(true);
	em_render_escape_menu(true);
	write_preference("language = en\n");
	select_language(L10N_SPANISH);
	assert(resolution_calls == 2);
	assert_preference("language = en\n");

	write_preference("language = es\n");
	resolution_fails = false;
	select_language(L10N_ENGLISH);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(resolution_calls == 3);
	assert_preference("language = en\n");

	pf_test_fail_replace(true);
	select_language(L10N_SPANISH);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(resolution_calls == 4 && save_failure_logs == 1);
	assert_preference("language = en\n");
	assert_no_preference_temporary_files();
	select_language(L10N_SPANISH);
	assert(resolution_calls == 4);
	assert_preference("language = en\n");

	pf_test_fail_replace(false);
	struct stat before, after;
	assert(stat(preference_path, &before) == 0);
	select_language(L10N_ENGLISH);
	assert(l10n_current_language() == L10N_ENGLISH);
	assert(resolution_calls == 5);
	assert(stat(preference_path, &after) == 0);
	assert(before.st_ino != after.st_ino);
	assert_preference("language = en\n");
	select_language(L10N_SPANISH);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(resolution_calls == 6);
	assert_preference("language = es\n");
}

static void test_explicit_persistence_opt_out(void)
{
	file_snapshot_t preference;
	snapshot_file(preference_path, &preference);
	resolution_calls = 0;
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(em_init_escape_menu(NULL));
	select_language(L10N_SPANISH);
	assert(l10n_current_language() == L10N_SPANISH);
	assert(resolution_calls == 0);
	assert_file_unchanged(preference_path, &preference);
	em_destroy_escape_menu();
	l10n_shutdown();
}

static void test_startup_cycles(void)
{
	expected_start_tutorials_enabled = true;
	startup_preference_expected_missing = false;
	write_preference("language = es\n");
	run_startup(L10N_SPANISH, 2, check_missing_save_and_select_english);
	run_startup(L10N_ENGLISH, 1, select_spanish_before_restart);
	run_startup(L10N_SPANISH, 2, check_profiles_and_select_english);

	struct stat before, after;
	assert(stat(preference_path, &before) == 0);
	run_startup(L10N_ENGLISH, 1, NULL);
	assert(stat(preference_path, &after) == 0);
	assert(before.st_ino == after.st_ino);
	assert_preference("language = en\n");

	write_preference("language = fr\n");
	assert(stat(preference_path, &before) == 0);
	run_startup(L10N_ENGLISH, 1, NULL);
	assert(stat(preference_path, &after) == 0);
	assert(before.st_ino == after.st_ino);
	assert_preference("language = fr\n");

	write_preference("language = es\nlanguage = en\n");
	run_startup(L10N_ENGLISH, 1, NULL);
	assert_preference("language = es\nlanguage = en\n");

	write_preference("language = es\n");
	spanish_unavailable = true;
	assert(stat(preference_path, &before) == 0);
	run_startup(L10N_ENGLISH, 1, NULL);
	assert(stat(preference_path, &after) == 0);
	assert(before.st_ino == after.st_ino);
	assert_preference("language = es\n");
	spanish_unavailable = false;

	write_preference("language = es\ntutorials = disabled\n");
	expected_start_tutorials_enabled = false;
	run_startup(L10N_SPANISH, 2, NULL);
	assert_preference("language = es\ntutorials = disabled\n");
	expected_start_tutorials_enabled = true;

	assert(remove(preference_path) == 0);
	startup_preference_expected_missing = true;
	run_startup(L10N_ENGLISH, 1, NULL);
	assert(access(preference_path, F_OK) != 0);
	startup_preference_expected_missing = false;
	write_preference("language = en\n");

	write_preference("language = es\n");
	resolution_fails = true;
	run_startup(L10N_ENGLISH, 1, check_recovery_and_failed_replace);
	test_explicit_persistence_opt_out();
}

int main(void)
{
	assert(mkdtemp(fixture_root) != NULL);
	int length = snprintf(preference_path, sizeof(preference_path), "%s/%s",
	                      fixture_root, PF_PREFERENCE_FILENAME);
	assert(length > 0 && (size_t)length < sizeof(preference_path));
	length = snprintf(data_directory, sizeof(data_directory), "%s/data",
	                  fixture_root);
	assert(length > 0 && (size_t)length < sizeof(data_directory));
	length = snprintf(save_directory, sizeof(save_directory), "%s/data/saves",
	                  fixture_root);
	assert(length > 0 && (size_t)length < sizeof(save_directory));
	for (size_t index = 0; index < 3; index++) {
		length = snprintf(save_paths[index], sizeof(save_paths[index]),
		                  "%s/player_%02zu.sav", save_directory, index + 1);
		assert(length > 0 && (size_t)length < sizeof(save_paths[index]));
	}
	assert(mkdir(data_directory, 0700) == 0);

	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
		0, dm_get_logical_width(), dm_get_logical_height(), 32,
		SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = test_open_production_font();
	assert(g_font != NULL);
	SDL_LogGetOutputFunction(&original_log, &original_log_context);
	SDL_LogSetOutputFunction(test_log, NULL);

	test_startup_cycles();

	SDL_LogSetOutputFunction(original_log, original_log_context);
	TTF_CloseFont(g_font);
	g_font = NULL;
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(g_screen);
	g_screen = NULL;
	TTF_Quit();
	SDL_Quit();

	assert(remove(preference_path) == 0);
	for (size_t index = 0; index < 3; index++) {
		assert(remove(save_paths[index]) == 0);
	}
	assert(rmdir(save_directory) == 0);
	assert(rmdir(data_directory) == 0);
	assert(rmdir(fixture_root) == 0);
	puts("language preference startup and profile integration tests passed");
	return 0;
}
