#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "aux.h"
#include "code_window_cw.h"
#include "file_fl.h"
#include "levels_lv.h"
#include "storage/save_sv.h"

#define SAVE_DIRECTORY "data/saves"
#define SAVE_FORMAT_HEADER "# Assembly Architect save format v1\n"
#define CODE_BEGIN "code_begin"
#define CODE_END "code_end"

typedef enum save_read_status_t {
	SAVE_READ_LINE,
	SAVE_READ_EOF,
	SAVE_READ_ERROR
} save_read_status_t;

static save_read_status_t read_save_line(FILE *source, char *line,
		int line_size)
{
	if (fgets(line, line_size, source) != NULL) return SAVE_READ_LINE;
	if (ferror(source)) return SAVE_READ_ERROR;
	if (feof(source)) return SAVE_READ_EOF;
	errno = EIO;
	return SAVE_READ_ERROR;
}

static bool write_save_text(FILE *temporary, const char *text)
{
	return fputs(text, temporary) != EOF;
}

static void report_invalid_save(const char *operation)
{
	fprintf(stderr, "Could not %s: invalid or incomplete save data\n",
		operation);
}

static bool replace_save_file(const char *temporary_path,
		const char *save_path);

static void remove_temporary_save(const char *temporary_path)
{
	if (remove(temporary_path) != 0 && errno != ENOENT) {
		perror("Could not remove temporary player save");
	}
}

static bool finish_save_transform(FILE *source, FILE *temporary,
		const char *temporary_path, const char *save_path, bool valid)
{
	if (fclose(source) != 0) {
		perror("Could not close player save");
		valid = false;
	}
	if (ferror(temporary)) {
		fprintf(stderr, "Could not write temporary player save\n");
		valid = false;
	}
	if (fclose(temporary) != 0) {
		perror("Could not finish player save");
		valid = false;
	}
	if (!valid) {
		remove_temporary_save(temporary_path);
		return false;
	}
	return replace_save_file(temporary_path, save_path);
}

static bool get_player_save_path(int player_id, char *path, size_t path_size)
{
	char relative_path[64];
	int written = snprintf(relative_path, sizeof(relative_path),
			"%s/player_%02d.sav", SAVE_DIRECTORY, player_id);
	if (written < 0 || (size_t)written >= sizeof(relative_path)) return false;
	ax_get_resource_path(path, path_size, relative_path);
	return true;
}

static bool ensure_save_directory(void)
{
	char path[512];
	ax_get_resource_path(path, sizeof(path), SAVE_DIRECTORY);
	if (mkdir(path, 0755) == 0 || errno == EEXIST) return true;
	perror("Could not create save directory");
	return false;
}

static bool write_default_save(int player_id)
{
	char path[512];
	if (!get_player_save_path(player_id, path, sizeof(path))) return false;
	FILE *file = fopen(path, "w");
	if (file == NULL) {
		perror("Could not create player save");
		return false;
	}

	fprintf(file, "%s[player]\nid = %d\n\n", SAVE_FORMAT_HEADER, player_id);
	for (int level_id = 0; level_id < LV_LEVEL_QUANTITY; level_id++) {
		fprintf(file, "[level %02d]\nunlocked = %s\n%s\n", level_id,
			level_id == 0 ? "true" : "false", CODE_BEGIN);
		if (level_id == 1) {
			fputs(FL_L1_CODE_1, file);
			fputs(FL_L1_CODE_2, file);
			fputs(FL_L1_CODE_3, file);
		} else if (level_id == 8) {
			fputs(FL_L8_CODE_1, file);
			fputs(FL_L8_CODE_2, file);
		}
		fprintf(file, "%s\n\n", CODE_END);
	}
	if (fclose(file) != 0) {
		perror("Could not finish player save");
		return false;
	}
	return true;
}

static bool replace_save_file(const char *temporary_path, const char *save_path)
{
	if (rename(temporary_path, save_path) == 0) return true;
	perror("Could not replace player save");
	remove_temporary_save(temporary_path);
	return false;
}

void sv_save_init_default(void)
{
	if (!ensure_save_directory()) return;
	for (int player_id = SV_ARCHITECT_EXECUTOR_X;
		 player_id <= SV_ARCHITECT_HANDLER_Z; player_id++) {
		char path[512];
		if (!get_player_save_path(player_id, path, sizeof(path))) continue;
		if (access(path, F_OK) != 0) write_default_save(player_id);
	}
}

void sv_load_architect(int player_id, bool *levels_array)
{
	assert(player_id >= SV_ARCHITECT_EXECUTOR_X &&
		player_id <= SV_ARCHITECT_HANDLER_Z);
	assert(levels_array != NULL);
	for (int level_id = 0; level_id < LV_LEVEL_QUANTITY; level_id++) {
		levels_array[level_id] = false;
	}

	char path[512];
	if (!get_player_save_path(player_id, path, sizeof(path))) return;
	FILE *file = fopen(path, "r");
	if (file == NULL) return;

	char line[512];
	int level_id = -1;
	while (fgets(line, sizeof(line), file) != NULL) {
		if (sscanf(line, "[level %d]", &level_id) == 1) continue;
		if (level_id >= 0 && level_id < LV_LEVEL_QUANTITY &&
			strncmp(line, "unlocked = ", 11) == 0) {
			levels_array[level_id] = strcmp(line + 11, "true\n") == 0;
			level_id = -1;
		}
	}
	fclose(file);
}

void sv_load_level_code(int player_id, int level_id)
{
	char path[512];
	if (!get_player_save_path(player_id, path, sizeof(path))) return;
	FILE *file = fopen(path, "r");
	if (file == NULL) return;

	char line[512];
	bool selected = false;
	bool reading_code = false;
	while (fgets(line, sizeof(line), file) != NULL) {
		int found_level = -1;
		if (sscanf(line, "[level %d]", &found_level) == 1) {
			selected = found_level == level_id;
			reading_code = false;
			continue;
		}
		if (!selected) continue;
		if (strncmp(line, CODE_BEGIN, strlen(CODE_BEGIN)) == 0) {
			reading_code = true;
			continue;
		}
		if (strncmp(line, CODE_END, strlen(CODE_END)) == 0) break;
		if (reading_code && line[0] != '\n') {
			line[strcspn(line, "\n")] = '\0';
			cw_add_saved_line(line);
		}
	}
	fclose(file);
	cw_update_saved_jump_instructions();
}

void sv_save_level_code(int player_id, int level_id)
{
	char path[512];
	char temporary_path[544];
	if (!get_player_save_path(player_id, path, sizeof(path))) return;
	snprintf(temporary_path, sizeof(temporary_path), "%s.tmp", path);
	FILE *source = fopen(path, "r");
	FILE *temporary = fopen(temporary_path, "w");
	if (source == NULL || temporary == NULL) {
		perror("Could not save player level");
		if (source != NULL && fclose(source) != 0) {
			perror("Could not close player save");
		}
		if (temporary != NULL) {
			if (fclose(temporary) != 0) {
				perror("Could not close temporary player save");
			}
			remove_temporary_save(temporary_path);
		}
		return;
	}

	char line[512];
	bool selected = false;
	bool target_level_found = false;
	bool target_unlocked_found = false;
	bool target_code_found = false;
	bool in_code_block = false;
	bool valid = true;
	while (valid) {
		save_read_status_t read_status =
			read_save_line(source, line, sizeof(line));
		if (read_status == SAVE_READ_EOF) break;
		if (read_status == SAVE_READ_ERROR) {
			perror("Could not read player save");
			valid = false;
			break;
		}

		int found_level = -1;
		if (sscanf(line, "[level %d]", &found_level) == 1) {
			if (in_code_block ||
				(found_level == level_id && target_level_found)) {
				report_invalid_save("save player level");
				valid = false;
				break;
			}
			selected = found_level == level_id;
			if (selected) target_level_found = true;
			if (!write_save_text(temporary, line)) valid = false;
			continue;
		}

		if (strncmp(line, CODE_BEGIN, strlen(CODE_BEGIN)) == 0) {
			if (in_code_block || (selected && target_code_found)) {
				report_invalid_save("save player level");
				valid = false;
				break;
			}
			in_code_block = true;
			if (!selected) {
				if (!write_save_text(temporary, line)) valid = false;
				continue;
			}

			target_code_found = true;
			if (!write_save_text(temporary, CODE_BEGIN "\n")) {
				valid = false;
				break;
			}
			write_player_code_to_file(temporary);
			if (ferror(temporary)) {
				fprintf(stderr, "Could not write player code to temporary save\n");
				valid = false;
				break;
			}

			bool end_found = false;
			while (valid) {
				read_status = read_save_line(source, line, sizeof(line));
				if (read_status == SAVE_READ_EOF) {
					report_invalid_save("save player level");
					valid = false;
					break;
				}
				if (read_status == SAVE_READ_ERROR) {
					perror("Could not read player save");
					valid = false;
					break;
				}
				if (strncmp(line, CODE_BEGIN, strlen(CODE_BEGIN)) == 0) {
					report_invalid_save("save player level");
					valid = false;
					break;
				}
				if (strncmp(line, CODE_END, strlen(CODE_END)) == 0) {
					in_code_block = false;
					end_found = true;
					break;
				}
			}
			if (!valid) break;
			if (!end_found) {
				report_invalid_save("save player level");
				valid = false;
				break;
			}
			if (!write_save_text(temporary, CODE_END "\n")) {
				valid = false;
				break;
			}
			continue;
		}

		if (strncmp(line, CODE_END, strlen(CODE_END)) == 0) {
			if (!in_code_block) {
				report_invalid_save("save player level");
				valid = false;
				break;
			}
			in_code_block = false;
			if (!write_save_text(temporary, line)) valid = false;
			continue;
		}

		if (strncmp(line, "unlocked = ", 11) == 0) {
			if (selected) {
				if (target_unlocked_found) {
					report_invalid_save("save player level");
					valid = false;
					break;
				}
				target_unlocked_found = true;
				if (!write_save_text(temporary, "unlocked = true\n")) {
					valid = false;
				}
			} else if (!write_save_text(temporary, line)) {
				valid = false;
			}
			continue;
		}
		if (!write_save_text(temporary, line)) valid = false;
	}
	if (valid && (in_code_block || !target_level_found ||
		!target_unlocked_found || !target_code_found)) {
		report_invalid_save("save player level");
		valid = false;
	}
	finish_save_transform(source, temporary, temporary_path, path, valid);
}

void sv_unlock_level(int player_id, int level_id)
{
	char path[512];
	char temporary_path[544];
	if (!get_player_save_path(player_id, path, sizeof(path))) return;
	snprintf(temporary_path, sizeof(temporary_path), "%s.tmp", path);
	FILE *source = fopen(path, "r");
	FILE *temporary = fopen(temporary_path, "w");
	if (source == NULL || temporary == NULL) {
		perror("Could not unlock player level");
		if (source != NULL && fclose(source) != 0) {
			perror("Could not close player save");
		}
		if (temporary != NULL) {
			if (fclose(temporary) != 0) {
				perror("Could not close temporary player save");
			}
			remove_temporary_save(temporary_path);
		}
		return;
	}

	char line[512];
	bool selected = false;
	bool target_level_found = false;
	bool target_unlocked_found = false;
	bool target_code_found = false;
	bool in_code_block = false;
	bool valid = true;
	while (valid) {
		save_read_status_t read_status =
			read_save_line(source, line, sizeof(line));
		if (read_status == SAVE_READ_EOF) break;
		if (read_status == SAVE_READ_ERROR) {
			perror("Could not read player save");
			valid = false;
			break;
		}

		int found_level = -1;
		if (sscanf(line, "[level %d]", &found_level) == 1) {
			if (in_code_block ||
				(found_level == level_id && target_level_found)) {
				report_invalid_save("unlock player level");
				valid = false;
				break;
			}
			selected = found_level == level_id;
			if (selected) target_level_found = true;
		}

		if (strncmp(line, CODE_BEGIN, strlen(CODE_BEGIN)) == 0) {
			if (in_code_block || (selected && target_code_found)) {
				report_invalid_save("unlock player level");
				valid = false;
				break;
			}
			in_code_block = true;
			if (selected) target_code_found = true;
		} else if (strncmp(line, CODE_END, strlen(CODE_END)) == 0) {
			if (!in_code_block) {
				report_invalid_save("unlock player level");
				valid = false;
				break;
			}
			in_code_block = false;
		}

		if (selected && strncmp(line, "unlocked = ", 11) == 0) {
			if (target_unlocked_found) {
				report_invalid_save("unlock player level");
				valid = false;
				break;
			}
			target_unlocked_found = true;
			if (!write_save_text(temporary, "unlocked = true\n")) {
				valid = false;
			}
		} else if (!write_save_text(temporary, line)) {
			valid = false;
		}
	}
	if (valid && (in_code_block || !target_level_found ||
		!target_unlocked_found || !target_code_found)) {
		report_invalid_save("unlock player level");
		valid = false;
	}
	finish_save_transform(source, temporary, temporary_path, path, valid);
}
