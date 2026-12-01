#ifndef UTF8_U8_H
#define UTF8_U8_H

#include <stdbool.h>
#include <stddef.h>

/* Lengths and offsets count bytes. A length-delimited NUL byte is valid UTF-8. */
bool u8_is_valid(const char *text, size_t length);

/* Advances one code point from a valid boundary; output is unchanged on failure. */
bool u8_next_boundary(const char *text, size_t length, size_t offset,
                      size_t *next_offset);

/* Validates the byte span and reports whether offset is a code-point boundary. */
bool u8_is_boundary(const char *text, size_t length, size_t offset);

#endif
