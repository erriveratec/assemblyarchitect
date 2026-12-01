#include "utf8_u8.h"

#include <stdint.h>

static bool u8_codepoint_length(const char *text, size_t length, size_t offset,
                                size_t *codepoint_length)
{
	if (text == NULL || codepoint_length == NULL || offset >= length) {
		return false;
	}

	const unsigned char first = (unsigned char)text[offset];
	size_t count;
	uint32_t codepoint;
	uint32_t minimum;
	if (first <= 0x7f) {
		count = 1;
		codepoint = first;
		minimum = 0;
	} else if (first >= 0xc2 && first <= 0xdf) {
		count = 2;
		codepoint = first & 0x1f;
		minimum = 0x80;
	} else if (first >= 0xe0 && first <= 0xef) {
		count = 3;
		codepoint = first & 0x0f;
		minimum = 0x800;
	} else if (first >= 0xf0 && first <= 0xf4) {
		count = 4;
		codepoint = first & 0x07;
		minimum = 0x10000;
	} else {
		return false;
	}

	if (count > length - offset) {
		return false;
	}
	for (size_t index = 1; index < count; index++) {
		unsigned char continuation = (unsigned char)text[offset + index];
		if ((continuation & 0xc0) != 0x80) {
			return false;
		}
		codepoint = (codepoint << 6) | (continuation & 0x3f);
	}
	if (codepoint < minimum || codepoint > 0x10ffff ||
	    (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
		return false;
	}

	*codepoint_length = count;
	return true;
}

bool u8_is_valid(const char *text, size_t length)
{
	if (text == NULL) {
		return false;
	}
	for (size_t offset = 0; offset < length;) {
		size_t count = 0;
		if (!u8_codepoint_length(text, length, offset, &count)) {
			return false;
		}
		offset += count;
	}
	return true;
}

bool u8_next_boundary(const char *text, size_t length, size_t offset,
                      size_t *next_offset)
{
	size_t count = 0;
	if (next_offset == NULL ||
	    !u8_codepoint_length(text, length, offset, &count)) {
		return false;
	}
	*next_offset = offset + count;
	return true;
}

bool u8_is_boundary(const char *text, size_t length, size_t offset)
{
	if (offset > length || !u8_is_valid(text, length)) {
		return false;
	}
	return offset == length ||
	       (((unsigned char)text[offset] & 0xc0) != 0x80);
}
