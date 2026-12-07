#ifndef TEST_LEVEL_FIXTURES_H
#define TEST_LEVEL_FIXTURES_H

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "level_text_lt.h"

static inline char *read_file(const char *path, size_t *length)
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

static inline void write_file(const char *path, const char *contents,
                              size_t length)
{
	FILE *file = fopen(path, "wb");
	assert(file != NULL);
	assert(fwrite(contents, 1, length, file) == length);
	assert(fclose(file) == 0);
}

static inline char *replace_once(const char *source, const char *needle,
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

static inline void level_text_path(char *path, size_t size, const char *root,
                                   int level_id)
{
	int length = snprintf(path, size, "%s/%02d/text.cfg", root, level_id);
	assert(length >= 0 && (size_t)length < size);
}

static inline char *create_fixture_root(void)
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

#endif
