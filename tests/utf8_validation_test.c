#include <assert.h>
#include <stddef.h>
#include <stdio.h>

#include "utf8_u8.h"

static void test_valid_sequences(void)
{
	static const char spanish[] =
		"Español Atrás Continuar áéíóú ÁÉÍÓÚ üÜ ñÑ ¿Listo? ¡Continúa!";
	static const char mixed[] = "MOV rax, [ib] -> MOV [ob], rax";
	static const char nul_delimited[] = {'A', '\0', 'B'};

	assert(u8_is_valid("", 0));
	assert(u8_is_valid("ASCII", sizeof("ASCII") - 1));
	assert(u8_is_valid("\xc3\xb1", 2));
	assert(u8_is_valid("\xe2\x82\xac", 3));
	assert(u8_is_valid("\xf0\x9f\x98\x80", 4));
	assert(u8_is_valid(spanish, sizeof(spanish) - 1));
	assert(u8_is_valid(mixed, sizeof(mixed) - 1));
	assert(u8_is_valid(nul_delimited, sizeof(nul_delimited)));
	assert(!u8_is_valid(NULL, 0));
}

static void test_boundaries(void)
{
	static const char text[] = "AÑ€😀Z";
	const size_t length = sizeof(text) - 1;
	const size_t expected[] = {1, 3, 6, 10, 11};
	size_t offset = 0;

	assert(u8_is_boundary(text, length, 0));
	for (size_t index = 0; index < sizeof(expected) / sizeof(expected[0]); index++) {
		size_t next = 0;
		assert(u8_next_boundary(text, length, offset, &next));
		assert(next == expected[index]);
		assert(u8_is_boundary(text, length, next));
		offset = next;
	}
	assert(offset == length);
	assert(!u8_is_boundary(text, length, 2));
	assert(!u8_is_boundary(text, length, 5));
	assert(!u8_is_boundary(text, length, 7));
	assert(!u8_is_boundary(text, length, length + 1));
}

static void test_invalid_sequences(void)
{
	static const char *invalid[] = {
		"\x80",             /* isolated continuation */
		"\xc2",             /* truncated two-byte sequence */
		"\xe2\x82",         /* truncated three-byte sequence */
		"\xf0\x9f\x98",     /* truncated four-byte sequence */
		"\xc0\x80",         /* overlong two-byte sequence */
		"\xe0\x80\x80",     /* overlong three-byte sequence */
		"\xf0\x80\x80\x80", /* overlong four-byte sequence */
		"\xed\xa0\x80",     /* UTF-16 surrogate */
		"\xf4\x90\x80\x80", /* above U+10FFFF */
		"\xf5\x80\x80\x80"  /* invalid leading byte */
	};

	for (size_t index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		size_t length = 0;
		while (invalid[index][length] != '\0') {
			length++;
		}
		assert(!u8_is_valid(invalid[index], length));
	}
	assert(!u8_is_valid("\xe2", 1));
	const char malformed_continuation[] = {
		(char)0xe2, 'A', (char)0xac
	};
	assert(!u8_is_valid(malformed_continuation,
	                    sizeof(malformed_continuation)));
}

static void test_failed_advancement_preserves_output(void)
{
	size_t next = 77;
	assert(!u8_next_boundary("\x80", 1, 0, &next));
	assert(next == 77);
	assert(!u8_next_boundary("A", 1, 1, &next));
	assert(next == 77);
	assert(!u8_next_boundary("A", 1, 0, NULL));
}

int main(void)
{
	test_valid_sequences();
	test_boundaries();
	test_invalid_sequences();
	test_failed_advancement_preserves_output();
	puts("UTF-8 validation tests passed");
	return 0;
}
