#include "storage/preferences_pf.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum {
	PF_LINE_MAX = 128
};

const char *pf_status_name(pf_status_t status)
{
	switch (status) {
	case PF_OK: return "success";
	case PF_MISSING: return "missing";
	case PF_INVALID: return "malformed preference";
	case PF_UNSUPPORTED_LANGUAGE: return "unsupported language";
	case PF_IO_ERROR: return "I/O error";
	case PF_INVALID_ARGUMENT: return "invalid argument";
	default: return "unknown preference status";
	}
}

#if defined(PREFERENCES_TESTING)
static bool pf_fail_replace;

void pf_test_fail_replace(bool fail)
{
	pf_fail_replace = fail;
}
#endif

static char *pf_trim(char *text)
{
	while (*text == ' ' || *text == '\t') text++;
	size_t length = strlen(text);
	while (length > 0 &&
	       (text[length - 1] == ' ' || text[length - 1] == '\t')) {
		text[--length] = '\0';
	}
	return text;
}

static pf_status_t pf_parse_line(char *line, size_t line_number,
                                 bool *language_seen,
                                 l10n_language_t *language)
{
	char *entry = pf_trim(line);
	if (*entry == '\0' || *entry == '#') return PF_OK;

	char *delimiter = strchr(entry, '=');
	if (delimiter == NULL || strchr(delimiter + 1, '=') != NULL) {
		fprintf(stderr, "preferences: malformed entry at line %zu\n",
		        line_number);
		return PF_INVALID;
	}
	*delimiter = '\0';
	char *key = pf_trim(entry);
	char *value = pf_trim(delimiter + 1);
	if (strcmp(key, "language") != 0 || *value == '\0' ||
	    *language_seen) {
		fprintf(stderr, "preferences: invalid or duplicate entry at line %zu\n",
		        line_number);
		return PF_INVALID;
	}
	if (!l10n_language_from_code(value, language)) {
		fprintf(stderr, "preferences: unsupported language at line %zu\n",
		        line_number);
		return PF_UNSUPPORTED_LANGUAGE;
	}
	*language_seen = true;
	return PF_OK;
}

pf_status_t pf_load_language(const char *path, l10n_language_t *language)
{
	if (path == NULL || *path == '\0' || language == NULL) {
		return PF_INVALID_ARGUMENT;
	}
	FILE *file = fopen(path, "rb");
	if (file == NULL) {
		if (errno == ENOENT) return PF_MISSING;
		fprintf(stderr, "preferences: could not read '%s': %s\n", path,
		        strerror(errno));
		return PF_IO_ERROR;
	}

	char line[PF_LINE_MAX + 1];
	size_t length = 0;
	size_t line_number = 1;
	bool language_seen = false;
	l10n_language_t parsed_language = L10N_ENGLISH;
	pf_status_t status = PF_OK;
	int character;

	while ((character = fgetc(file)) != EOF) {
		if (character == '\0' || (character != '\n' &&
		                          length == PF_LINE_MAX)) {
			fprintf(stderr, "preferences: NUL or overlong line at line %zu\n",
			        line_number);
			status = PF_INVALID;
			break;
		}
		if (character != '\n') {
			line[length++] = (char)character;
			continue;
		}

		line[length] = '\0';
		if (length > 0 && line[length - 1] == '\r') {
			line[--length] = '\0';
		}
		status = pf_parse_line(line, line_number, &language_seen,
		                       &parsed_language);
		if (status != PF_OK) break;
		length = 0;
		line_number++;
	}

	if (status == PF_OK && ferror(file)) {
		fprintf(stderr, "preferences: read failed: %s\n", strerror(errno));
		status = PF_IO_ERROR;
	}
	if (status == PF_OK && length > 0) {
		line[length] = '\0';
		if (line[length - 1] == '\r') line[--length] = '\0';
		status = pf_parse_line(line, line_number, &language_seen,
		                       &parsed_language);
	}
	if (fclose(file) != 0 && status == PF_OK) {
		fprintf(stderr, "preferences: close failed: %s\n", strerror(errno));
		status = PF_IO_ERROR;
	}
	if (status == PF_OK && !language_seen) {
		fprintf(stderr, "preferences: language entry is missing\n");
		status = PF_INVALID;
	}
	if (status == PF_OK) *language = parsed_language;
	return status;
}

pf_status_t pf_save_language(const char *path, l10n_language_t language)
{
	const char *code = l10n_language_code(language);
	if (path == NULL || *path == '\0' || code == NULL) {
		return PF_INVALID_ARGUMENT;
	}

	size_t path_length = strlen(path);
	static const char temporary_suffix[] = ".tmp.XXXXXX";
	if (path_length > SIZE_MAX - sizeof(temporary_suffix)) {
		return PF_INVALID_ARGUMENT;
	}
	size_t temporary_size = path_length + sizeof(temporary_suffix);
	char *temporary_path = malloc(temporary_size);
	if (temporary_path == NULL) {
		fprintf(stderr, "preferences: temporary path allocation failed\n");
		return PF_IO_ERROR;
	}
	int written = snprintf(temporary_path, temporary_size, "%s%s", path,
	                       temporary_suffix);
	if (written < 0 || (size_t)written >= temporary_size) {
		free(temporary_path);
		return PF_INVALID_ARGUMENT;
	}

	int descriptor = mkstemp(temporary_path);
	if (descriptor < 0) {
		fprintf(stderr, "preferences: could not create temporary file: %s\n",
		        strerror(errno));
		free(temporary_path);
		return PF_IO_ERROR;
	}
	FILE *file = fdopen(descriptor, "wb");
	if (file == NULL) {
		int saved_errno = errno;
		close(descriptor);
		remove(temporary_path);
		fprintf(stderr, "preferences: could not open temporary stream: %s\n",
		        strerror(saved_errno));
		free(temporary_path);
		return PF_IO_ERROR;
	}

	bool write_ok = fprintf(file, "language = %s\n", code) >= 0;
	if (write_ok && fflush(file) != 0) write_ok = false;
	if (write_ok && fsync(fileno(file)) != 0) write_ok = false;
	int close_result = fclose(file);
	if (!write_ok || close_result != 0) {
		fprintf(stderr, "preferences: could not finish temporary file: %s\n",
		        strerror(errno));
		remove(temporary_path);
		free(temporary_path);
		return PF_IO_ERROR;
	}

#if defined(PREFERENCES_TESTING)
	if (pf_fail_replace) {
		errno = EIO;
	} else
#endif
	if (rename(temporary_path, path) == 0) {
		free(temporary_path);
		return PF_OK;
	}

	fprintf(stderr, "preferences: could not replace file: %s\n",
	        strerror(errno));
	remove(temporary_path);
	free(temporary_path);
	return PF_IO_ERROR;
}
