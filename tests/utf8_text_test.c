#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>

#include "draw_dw.h"
#include "aux.h"
#include "media/audio_au.h"
#include "sdl_config.h"
#include "text_tx.h"
#include "utf8_u8.h"

static texture_t *test_create_text_tex(const char *text, SDL_Color color);
static int test_size_utf8(TTF_Font *font, const char *text, int *width,
                          int *height);
static int test_play_channel(int channel, Mix_Chunk *chunk, int loops);
static void *test_malloc(size_t size);

#define dw_create_text_tex test_create_text_tex
#define TTF_SizeUTF8 test_size_utf8
#define Mix_PlayChannel test_play_channel
#define malloc test_malloc
#include "../source/text_tx.c"
#undef malloc
#undef Mix_PlayChannel
#undef TTF_SizeUTF8
#undef dw_create_text_tex

static bool fail_next_texture;
static bool fail_next_space_texture;
static bool fail_next_allocation;
static size_t render_calls;
static size_t invalid_render_calls;
static size_t last_render_length;
static char last_render[2048];
static int size_utf8_calls;
static int sound_calls;

static texture_t *test_create_text_tex(const char *text, SDL_Color color)
{
	render_calls++;
	if (text == NULL || !u8_is_valid(text, strlen(text))) {
		invalid_render_calls++;
		return NULL;
	}

	last_render_length = strlen(text);
	if (last_render_length < sizeof(last_render)) {
		memcpy(last_render, text, last_render_length + 1);
	}
	if (fail_next_texture) {
		fail_next_texture = false;
		return NULL;
	}
	if (fail_next_space_texture && strcmp(text, " ") == 0) {
		fail_next_space_texture = false;
		return NULL;
	}
	return dw_create_text_tex(text, color);
}

static int test_size_utf8(TTF_Font *font, const char *text, int *width,
                          int *height)
{
	size_utf8_calls++;
	return TTF_SizeUTF8(font, text, width, height);
}

static int test_play_channel(int channel, Mix_Chunk *chunk, int loops)
{
	(void)channel;
	(void)chunk;
	(void)loops;
	sound_calls++;
	return 0;
}

static void *test_malloc(size_t size)
{
	if (fail_next_allocation) {
		fail_next_allocation = false;
		return NULL;
	}
	return malloc(size);
}

static void reset_render_log(void)
{
	render_calls = 0;
	invalid_render_calls = 0;
	last_render_length = 0;
	last_render[0] = '\0';
}

static int measured_width(const char *text, int text_height)
{
	texture_t *texture = dw_create_text_tex((char *)text, C_WHITE);
	assert(texture != NULL && texture->h > 0);
	int width = (int)((int64_t)texture->w * text_height / texture->h);
	dw_free_texture(texture);
	return width;
}

static void assert_rows_valid(const tx_styled_text_t *message)
{
	assert(message != NULL);
	assert(message->row_count > 0);
	for (int row = 0; row < message->row_count; row++) {
		const char *text = message->rows[row].test_text;
		assert(text != NULL);
		size_t length = strlen(text);
		assert(u8_is_valid(text, length));
		assert(u8_is_boundary(text, length, length));
	}
	assert(invalid_render_calls == 0);
}

static void test_production_render_and_measurement(void)
{
	static const char *samples[] = {
		"Español", "Atrás", "Continuar", "áéíóú", "ÁÉÍÓÚ",
		"üÜ", "ñÑ", "¿Listo?", "¡Continúa!", "MOV rax, [ib]"
	};
	for (size_t index = 0; index < sizeof(samples) / sizeof(samples[0]); index++) {
		texture_t *texture = dw_create_text_tex((char *)samples[index], C_WHITE);
		assert(texture != NULL && texture->w > 0 && texture->h > 0);
		int width = 0;
		int height = 0;
		assert(TTF_SizeUTF8(g_font, samples[index], &width, &height) == 0);
		assert(width > 0 && height > 0);
		assert(texture->w == width && texture->h == height);
		dw_free_texture(texture);
	}

	char malformed[] = {(char)0xc3, '\0'};
	assert(dw_create_text_tex(NULL, C_WHITE) == NULL);
	assert(dw_create_text_tex("", C_WHITE) == NULL);
	assert(dw_create_text_tex(malformed, C_WHITE) == NULL);
	assert(!check_text_fits_width_by_height(malformed, 35, 100));
	assert(!check_text_fits_width_by_height(NULL, 35, 100));
	assert(check_text_fits_width_by_height("", 35, 100));
	assert(get_text_width_fits_height(35, malformed) == 0);
	assert(ax_get_text_h_fit_w(100, malformed) == 0);
	assert(ax_get_wrapped_text_height(300, 35, malformed) == 0);
	assert(dw_create_text_tex_array_by_h(
		300, 35, C_WHITE, malformed) == NULL);

	SDL_Rect content = {.x = 0, .y = 0, .w = 500, .h = 200};
	assert(tx_create_styled_text(content, 35, malformed, NULL, NULL) == NULL);
}

static void test_utf8_wrapping(void)
{
	const int text_height = 35;
	static const char spanish_word[] = "Español";
	int exact_width = measured_width(spanish_word, text_height);
	tx_styled_text_t *message = tx_create_styled_text_for_width(
		exact_width, text_height, spanish_word, NULL);
	assert_rows_valid(message);
	assert(message->row_count == 1);
	assert(strcmp(message->rows[0].test_text, spanish_word) == 0);
	tx_free_styled_text(message);

	message = tx_create_styled_text_for_width(
		exact_width - 1, text_height, spanish_word, NULL);
	assert_rows_valid(message);
	assert(message->row_count > 1);
	tx_free_styled_text(message);

	static const char long_word[] = "áéíóúÁÉÍÓÚüÜñÑ";
	int one_character_width = measured_width("á", text_height);
	message = tx_create_styled_text_for_width(
		one_character_width, text_height, long_word, NULL);
	assert_rows_valid(message);
	assert(message->row_count > 1);
	size_t reconstructed = 0;
	for (int row = 0; row < message->row_count; row++) {
		reconstructed += strlen(message->rows[row].test_text);
	}
	assert(reconstructed == strlen(long_word));
	tx_free_styled_text(message);

	tx_styled_text_options_t highlighted = {
		.highlight_arch_tokens = true,
		.body_color = C_WHITE
	};
	static const char mixed[] = "Español MOV rax, [ib] ñ";
	message = tx_create_styled_text_for_width(
		190, text_height, mixed, &highlighted);
	assert_rows_valid(message);
	tx_free_styled_text(message);

	message = tx_create_styled_text_for_width(
		500, text_height, "one\n\ntwo", NULL);
	assert_rows_valid(message);
	assert(message->row_count == 3);
	assert(message->rows[1].test_text[0] == '\0');
	tx_free_styled_text(message);

	int ascii_boundary_width = measured_width("one ", text_height);
	message = tx_create_styled_text_for_width(
		ascii_boundary_width, text_height, "one two", NULL);
	assert_rows_valid(message);
	assert(message->row_count == 2);
	assert(strcmp(message->rows[0].test_text, "one ") == 0);
	assert(strcmp(message->rows[1].test_text, "two") == 0);
	tx_free_styled_text(message);

	char legacy_text[] = "Español Hola";
	int legacy_width = measured_width("Español ", text_height) + 1;
	texture_array_t *legacy = dw_create_text_tex_array_by_h(
		legacy_width, text_height, C_WHITE, legacy_text);
	assert(legacy != NULL && legacy->size == 2);
	texture_t *first_word = dw_create_text_tex("Español", C_WHITE);
	texture_t *second_word = dw_create_text_tex("Hola", C_WHITE);
	assert(first_word != NULL && second_word != NULL);
	assert(legacy->t[0] != NULL && legacy->t[1] != NULL);
	assert(legacy->t[0]->w == first_word->w);
	assert(legacy->t[1]->w == second_word->w);
	dw_free_texture(first_word);
	dw_free_texture(second_word);
	dw_free_texture_array(legacy);
}

static void test_utf8_measurement_fallback(void)
{
	tx_styled_text_options_t highlighted = {
		.highlight_arch_tokens = true,
		.body_color = C_WHITE
	};
	fail_next_space_texture = true;
	int calls_before = size_utf8_calls;
	tx_styled_text_t *message = tx_create_styled_text_for_width(
		500, 35, "MOV rax", &highlighted);
	assert_rows_valid(message);
	assert(size_utf8_calls > calls_before);
	tx_free_styled_text(message);
}

static void test_typewriter_progression(void)
{
	Mix_Chunk dummy_chunk = {0};
	g_sfx_type = &dummy_chunk;
	SDL_Rect box = {.x = 0, .y = 0, .w = 1200, .h = 130};
	texture_t *texture = NULL;
	size_t index = 0;
	int sounds_before = sound_calls;
	reset_render_log();

	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 1 && strcmp(last_render, "A") == 0);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 3 && strcmp(last_render, "AÑ") == 0);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == strlen("AÑB") && strcmp(last_render, "AÑB") == 0);
	assert(tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(sound_calls == sounds_before + 3);
	assert(invalid_render_calls == 0);
	dw_free_texture(texture);

	texture = NULL;
	index = 2;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 3 && strcmp(last_render, "AÑ") == 0);
	assert(sound_calls == sounds_before + 4);
	dw_free_texture(texture);

	texture = NULL;
	index = 0;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "A ", &index, C_WHITE));
	assert(sound_calls == sounds_before + 5);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "A ", &index, C_WHITE));
	assert(index == 2);
	assert(sound_calls == sounds_before + 5);
	dw_free_texture(texture);

	texture = NULL;
	index = 0;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "ñ", &index, C_WHITE));
	assert(index == strlen("ñ"));
	assert(sound_calls == sounds_before + 6);
	dw_free_texture(texture);

	texture = NULL;
	index = 0;
	assert(tx_draw_create_typewriter_text(
		&texture, box, "", &index, C_WHITE));
	assert(index == 0 && texture == NULL);
	assert(tx_draw_create_typewriter_text(
		&texture, box, "A", &(size_t){1}, C_WHITE));
	assert(texture == NULL);
}

static void test_long_typewriter_and_failures(void)
{
	char long_text[270];
	memset(long_text, 'A', 254);
	memcpy(long_text + 254, "ñ", strlen("ñ"));
	memset(long_text + 256, 'B', 8);
	long_text[264] = '\0';

	SDL_Rect box = {.x = 0, .y = 0, .w = 1200, .h = 130};
	texture_t *texture = NULL;
	size_t index = 0;
	reset_render_log();
	while (index < 254) {
		assert(!tx_draw_create_typewriter_text(
			&texture, box, long_text, &index, C_WHITE));
	}
	assert(index == 254);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, long_text, &index, C_WHITE));
	assert(index == 256);
	assert(last_render_length == index);
	assert(u8_is_valid(last_render, last_render_length));
	while (index < strlen(long_text)) {
		assert(!tx_draw_create_typewriter_text(
			&texture, box, long_text, &index, C_WHITE));
		assert(last_render_length == index);
	}
	assert(index == strlen(long_text));
	assert(strcmp(last_render, long_text) == 0);
	assert(tx_draw_create_typewriter_text(
		&texture, box, long_text, &index, C_WHITE));
	dw_free_texture(texture);

	texture = NULL;
	index = 0;
	fail_next_allocation = true;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 0 && texture == NULL);

	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 1 && texture != NULL);
	texture_t *previous = texture;
	fail_next_texture = true;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 1 && texture == previous);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 3);
	dw_free_texture(texture);

	texture = NULL;
	index = 2;
	fail_next_allocation = true;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 1 && texture == NULL);
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == 3);
	dw_free_texture(texture);

	texture = NULL;
	index = 99;
	size_t calls_before = render_calls;
	assert(tx_draw_create_typewriter_text(
		&texture, box, "AÑB", &index, C_WHITE));
	assert(index == strlen("AÑB") && texture == NULL);
	assert(render_calls == calls_before);

	char invalid[] = {(char)0xc3, '\0'};
	index = 0;
	assert(!tx_draw_create_typewriter_text(
		&texture, box, invalid, &index, C_WHITE));
	assert(index == 0 && texture == NULL);
	assert(!tx_draw_create_typewriter_text(
		NULL, box, "A", &index, C_WHITE));
	assert(!tx_draw_create_typewriter_text(
		&texture, box, "A", NULL, C_WHITE));
	assert(!tx_draw_create_typewriter_text(
		&texture, box, NULL, &index, C_WHITE));
}

int main(void)
{
	assert(SDL_Init(0) == 0);
	assert(TTF_Init() == 0);
	g_screen = SDL_CreateRGBSurfaceWithFormat(
		0, 1920, 1080, 32, SDL_PIXELFORMAT_RGBA32);
	assert(g_screen != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(g_screen);
	assert(g_renderer != NULL);
	g_font = TTF_OpenFont("fonts/DOSVGA437.ttf", 130);
	assert(g_font != NULL);

	test_production_render_and_measurement();
	test_utf8_wrapping();
	test_utf8_measurement_fallback();
	test_typewriter_progression();
	test_long_typewriter_and_failures();

	assert(invalid_render_calls == 0);
	TTF_CloseFont(g_font);
	g_font = NULL;
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(g_screen);
	g_screen = NULL;
	TTF_Quit();
	SDL_Quit();
	puts("UTF-8 text rendering tests passed");
	return 0;
}
