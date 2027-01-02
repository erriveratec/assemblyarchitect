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
#include "localization_l10n.h"
#include "media/audio_au.h"
#include "sdl_config.h"
#include "text_tx.h"
#include "test_production_font.h"
#include "utf8_u8.h"
#include "ui/run_result_rr.h"
#include "ui/run_result_rr_internal.h"
#include "ui/screens/screen_common_sc.h"

static texture_t *test_create_text_tex(const char *text, SDL_Color color);
static int test_size_utf8(TTF_Font *font, const char *text, int *width,
                          int *height);
static int test_play_channel(int channel, Mix_Chunk *chunk, int loops);
static void *test_malloc(size_t size);
static void test_global_message_localization(void);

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

#define dw_create_text_tex test_create_text_tex
#include "../source/ui/screens/screen_common_sc.c"
#undef dw_create_text_tex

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
		"üÜ", "ñÑ", "¿LISTO?", "¡CONTINÚA!", "MENÚ DE PAUSA",
		"INGLÉS", "ESPAÑOL", "ATRÁS", "MUEVE RAX DESDE [IB]",
		"MOV rax, [ib]", "PRESIONA ESPACIO", "ELIGE TU ARQUITECTO",
		"Ejecutor entre ramas", "Operativo de bucle cedente",
		"Gestor de ZF", "INTRODUCCIÓN A LA ARQUITECTURA",
		"UNIDAD DE FLUJO DE SALTOS", "NÚCLEO DE CÓMPUTO",
		"MOTOR DE BIFURCACIONES", "MÓDULO AVANZADO",
		"SELECCIONAR SECTOR", "SELECCIONAR NIVEL", "CONTINUAR"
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

typedef struct accent_pair_t {
	Uint32 codepoint;
	const char *base;
	const char *accented;
} accent_pair_t;

static Uint32 surface_pixel(SDL_Surface *surface, int x, int y)
{
	Uint32 pixel = 0;
	memcpy(&pixel,
	       (const Uint8 *)surface->pixels + y * surface->pitch +
		       x * surface->format->BytesPerPixel,
	       (size_t)surface->format->BytesPerPixel);
	return pixel;
}

static bool surface_pixel_is_ink(SDL_Surface *surface, int x, int y,
	                             bool has_color_key, Uint32 color_key)
{
	Uint32 pixel = surface_pixel(surface, x, y);
	if (has_color_key) {
		return pixel != color_key;
	}
	Uint8 red, green, blue, alpha;
	SDL_GetRGBA(pixel, surface->format, &red, &green, &blue, &alpha);
	return alpha != 0;
}

static void test_accented_glyph_semantics(void)
{
	static const accent_pair_t pairs[] = {
		{0x00c1, "A", "\xC3\x81"}, {0x00c9, "E", "\xC3\x89"},
		{0x00cd, "I", "\xC3\x8D"}, {0x00d3, "O", "\xC3\x93"},
		{0x00da, "U", "\xC3\x9A"}, {0x00dc, "U", "\xC3\x9C"},
		{0x00d1, "N", "\xC3\x91"}, {0x00e1, "a", "\xC3\xA1"},
		{0x00e9, "e", "\xC3\xA9"}, {0x00ed, "i", "\xC3\xAD"},
		{0x00f3, "o", "\xC3\xB3"}, {0x00fa, "u", "\xC3\xBA"},
		{0x00fc, "u", "\xC3\xBC"}, {0x00f1, "n", "\xC3\xB1"}
	};

	for (size_t index = 0; index < sizeof(pairs) / sizeof(pairs[0]); index++) {
		assert(TTF_GlyphIsProvided32(g_font, pairs[index].codepoint) != 0);
		SDL_Surface *base =
			TTF_RenderUTF8_Solid(g_font, pairs[index].base, C_WHITE);
		SDL_Surface *accented =
			TTF_RenderUTF8_Solid(g_font, pairs[index].accented, C_WHITE);
		assert(base != NULL && accented != NULL);
		assert(SDL_LockSurface(base) == 0);
		assert(SDL_LockSurface(accented) == 0);

		Uint32 base_color_key = 0;
		Uint32 accented_color_key = 0;
		bool base_has_color_key = SDL_GetColorKey(base, &base_color_key) == 0;
		bool accented_has_color_key =
			SDL_GetColorKey(accented, &accented_color_key) == 0;
		int width = base->w < accented->w ? base->w : accented->w;
		int height = base->h < accented->h ? base->h : accented->h;
		int lower_rows = height * 3 / 5;
		int upper_rows = height * 2 / 5;
		assert(width > 0 && lower_rows > 0 && upper_rows > 0);

		size_t lower_differences = 0;
		size_t lower_pixels = (size_t)width * (size_t)lower_rows;
		for (int row = 0; row < lower_rows; row++) {
			int base_y = base->h - 1 - row;
			int accented_y = accented->h - 1 - row;
			for (int x = 0; x < width; x++) {
				bool base_ink = surface_pixel_is_ink(
					base, x, base_y, base_has_color_key, base_color_key);
				bool accented_ink = surface_pixel_is_ink(
					accented, x, accented_y, accented_has_color_key,
					accented_color_key);
				lower_differences += base_ink != accented_ink;
			}
		}
		/* Accents should not replace or corrupt the lower base glyph. */
		assert((double)lower_differences / (double)lower_pixels <= 0.08);

		size_t upper_differences = 0;
		for (int y = 0; y < upper_rows; y++) {
			for (int x = 0; x < width; x++) {
				bool base_ink = surface_pixel_is_ink(
					base, x, y, base_has_color_key, base_color_key);
				bool accented_ink = surface_pixel_is_ink(
					accented, x, y, accented_has_color_key,
					accented_color_key);
				upper_differences += base_ink != accented_ink;
			}
		}
		assert(upper_differences > 0);

		SDL_UnlockSurface(accented);
		SDL_UnlockSurface(base);
		SDL_FreeSurface(accented);
		SDL_FreeSurface(base);
	}
}

static int surface_ink_count(SDL_Surface *surface, int first_row, int row_count)
{
	Uint32 color_key = 0;
	bool has_color_key = SDL_GetColorKey(surface, &color_key) == 0;
	int count = 0;
	assert(SDL_LockSurface(surface) == 0);
	for (int y = first_row; y < first_row + row_count; y++) {
		for (int x = 0; x < surface->w; x++) {
			count += surface_pixel_is_ink(
				surface, x, y, has_color_key, color_key);
		}
	}
	SDL_UnlockSurface(surface);
	return count;
}

static void test_inverted_punctuation_glyphs(void)
{
	static const struct {
		Uint32 codepoint;
		const char *normal;
		const char *inverted;
	} pairs[] = {
		{0x00bf, "?", "\xC2\xBF"},
		{0x00a1, "!", "\xC2\xA1"}
	};

	for (size_t index = 0; index < sizeof(pairs) / sizeof(pairs[0]); index++) {
		assert(TTF_GlyphIsProvided32(g_font, pairs[index].codepoint) != 0);
		SDL_Surface *normal =
			TTF_RenderUTF8_Solid(g_font, pairs[index].normal, C_WHITE);
		SDL_Surface *inverted =
			TTF_RenderUTF8_Solid(g_font, pairs[index].inverted, C_WHITE);
		assert(normal != NULL && inverted != NULL);
		int height = normal->h < inverted->h ? normal->h : inverted->h;
		int band_height = height * 2 / 5;
		assert(band_height > 0);
		int normal_top = surface_ink_count(normal, 0, band_height);
		int inverted_top = surface_ink_count(inverted, 0, band_height);
		int normal_bottom =
			surface_ink_count(normal, normal->h - band_height, band_height);
		int inverted_bottom =
			surface_ink_count(inverted, inverted->h - band_height, band_height);
		assert(inverted_top < normal_top);
		assert(inverted_bottom > normal_bottom);
		SDL_FreeSurface(inverted);
		SDL_FreeSurface(normal);
	}
}

static void test_global_message_localization(void)
{
	tx_text_box_options_t options = {
		.position = TX_CENTER_BOX,
		.large_box = true,
		.large_text = false
	};
	tx_init_global_msgs();
	assert(g_gbl_msgs != NULL);
	texture_array_t *english = g_gbl_msgs[TX_MSG_CLICKANY];
	SDL_Rect english_bounds;
	SDL_Rect content;
	assert(english != NULL);
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &english_bounds));
	assert(tx_get_text_box_rects(&options, NULL, &content, NULL));
	assert(english_bounds.w > 0 && english_bounds.w <= content.w);
	tx_bottom_msg(&options, TX_MSG_CLICKANY);
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == english);

	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	SDL_Rect spanish_bounds;
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &spanish_bounds));
	texture_array_t *spanish = g_gbl_msgs[TX_MSG_CLICKANY];
	assert(spanish != NULL && spanish != english);
	assert(spanish_bounds.w > english_bounds.w);
	assert(spanish_bounds.w <= content.w);
	tx_bottom_msg(&options, TX_MSG_CLICKANY);
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == spanish);
	tx_init_global_msgs();
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == spanish);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	uint64_t failed_revision = l10n_revision();
	SDL_Renderer *renderer = g_renderer;
	g_renderer = NULL;
	SDL_Rect retained_bounds;
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &retained_bounds));
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == spanish);
	assert(retained_bounds.w == spanish_bounds.w);
	assert(g_global_msgs_failed_revision == failed_revision);
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &retained_bounds));
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == spanish);
	assert(g_global_msgs_failed_revision == failed_revision);
	g_renderer = renderer;

	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &retained_bounds));
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == spanish);
	tx_init_global_msgs();
	assert(g_global_msgs_revision == failed_revision);
	assert(g_global_msgs_failed_revision == 0);
	english = g_gbl_msgs[TX_MSG_CLICKANY];
	assert(english != NULL && english != spanish);
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &english_bounds));
	assert(english_bounds.w < spanish_bounds.w);
	uint64_t english_revision = l10n_revision();
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(l10n_revision() == english_revision);
	tx_bottom_msg(&options, TX_MSG_CLICKANY);
	assert(g_gbl_msgs[TX_MSG_CLICKANY] == english);

	tx_destroy_global_msgs();
	assert(g_gbl_msgs == NULL);
	assert(g_global_msgs_revision == 0);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	tx_init_global_msgs();
	assert(g_gbl_msgs != NULL);
	assert(tx_get_bottom_msg_bounds(
		&options, TX_MSG_CLICKANY, &spanish_bounds));
	assert(spanish_bounds.w > english_bounds.w);
	tx_destroy_global_msgs();
}

static void test_catalog_utf8_bytes_reach_renderer(void)
{
	static const struct {
		l10n_key_t key;
		const char *expected;
	} samples[] = {
		{L10N_KEY_MENU_ESCAPE_HEADING, "MEN\xC3\x9A DE PAUSA"},
		{L10N_KEY_MESSAGE_CLICK_ANYWHERE,
		 "HAZ CLIC EN CUALQUIER LUGAR"},
		{L10N_KEY_LANGUAGE_ENGLISH, "INGL\xC3\x89S"},
		{L10N_KEY_LANGUAGE_SPANISH, "ESPA\xC3\x91OL"},
		{L10N_KEY_NAVIGATION_BACK, "ATR\xC3\x81S"},
		{L10N_KEY_NAVIGATION_CONTINUE, "CONTINUAR"},
		{L10N_KEY_RESULT_HEADING_COMPLETED,
		 "EJECUCI\xC3\x93N COMPLETADA"},
		{L10N_KEY_RESULT_HEADING_FAILED, "EJECUCI\xC3\x93N FALLIDA"},
		{L10N_KEY_RESULT_HEADING_INCONCLUSIVE,
		 "VALIDACI\xC3\x93N INCOMPLETA"},
		{L10N_KEY_RESULT_MESSAGE_SUCCESS,
		 "La ejecuci\xC3\xB3n produjo la salida esperada"},
		{L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY,
		 "No se puede leer un valor del Input Buffer [ib] porque est\xC3\xA1 vac\xC3\xADo"},
		{L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED,
		 "No se puede leer un Register antes de almacenar un valor"},
		{L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED,
		 "No se puede leer FLAG antes de que una comparaci\xC3\xB3n lo establezca"},
		{L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT,
		 "El Output Buffer [ob] no coincide con la salida esperada"},
		{L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED,
		 "La salida es correcta, pero no se procesaron todos los valores de entrada"},
		{L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED,
		 "La salida es correcta, pero se excedi\xC3\xB3 el l\xC3\xADmite de tama\xC3\xB1o del c\xC3\xB3" "digo"},
		{L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE,
		 "El Output Buffer [ob] contiene menos elementos de los esperados despu\xC3\xA9s de la ejecuci\xC3\xB3n"},
		{L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED,
		 "La salida es correcta para esta entrada, pero la ejecuci\xC3\xB3n falla con otra secuencia de entrada"},
		{L10N_KEY_RESULT_ACTION_INSPECT, "INSPECCIONAR"},
		{L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE,
		 "Validaci\xC3\xB3n con entradas adicionales no disponible; nivel no completado"},
		{L10N_KEY_SCREEN_TITLE_PROMPT, "PRESIONA ESPACIO"},
		{L10N_KEY_SCREEN_PLAYER_HEADING, "ELIGE TU ARQUITECTO"},
		{L10N_KEY_SCREEN_PLAYER_LORE_EXECUTOR, "Ejecutor entre ramas"},
		{L10N_KEY_SCREEN_PLAYER_LORE_OPERATIVE, "Operativo de bucle cedente"},
		{L10N_KEY_SCREEN_PLAYER_LORE_HANDLER, "Gestor de ZF"},
		{L10N_KEY_SCREEN_SECTOR_HEADING, "SELECCIONAR SECTOR"},
		{L10N_KEY_SCREEN_SECTOR_NAME_ARCHITECTURE,
		 "INTRODUCCI\xC3\x93N A LA ARQUITECTURA"},
		{L10N_KEY_SCREEN_SECTOR_NAME_JUMP_FLOW,
		 "UNIDAD DE FLUJO DE SALTOS"},
		{L10N_KEY_SCREEN_SECTOR_NAME_COMPUTATION,
		 "N\xC3\x9A" "CLEO DE C\xC3\x93MPUTO"},
		{L10N_KEY_SCREEN_SECTOR_NAME_BRANCHING,
		 "MOTOR DE BIFURCACIONES"},
		{L10N_KEY_SCREEN_SECTOR_NAME_ADVANCED,
		 "M\xC3\x93" "DULO AVANZADO"},
		{L10N_KEY_SCREEN_LEVEL_HEADING, "SELECCIONAR NIVEL"}
	};

	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	for (size_t index = 0; index < sizeof(samples) / sizeof(samples[0]); index++) {
		l10n_result_t translated = l10n_lookup_key(samples[index].key);
		assert(translated.status == L10N_OK);
		assert(strcmp(translated.text, samples[index].expected) == 0);

		texture_t *texture = test_create_text_tex(translated.text, C_WHITE);
		assert(texture != NULL);
		size_t expected_length = strlen(samples[index].expected);
		assert(last_render_length == expected_length);
		assert(memcmp(last_render, samples[index].expected,
		              expected_length + 1) == 0);
		dw_free_texture(texture);
	}
	assert(rr_initialize());
	tx_text_box_options_t box_options = {
		.position = TX_CENTER_BOX,
		.large_box = true,
		.large_text = false
	};
	SDL_Rect box;
	int text_height = 0;
	assert(tx_get_text_box_rects(&box_options, &box, NULL, &text_height));
	SDL_Rect content = dw_get_iface_content_box(box);
	SDL_Rect back_button;
	assert(rr_get_failure_back_button_rect(&back_button));
	SDL_Rect message_content = {
		.x = content.x,
		.y = 0,
		.w = content.w,
		.h = back_button.y - content.y - text_height
	};
	assert(message_content.w > 0 && message_content.h >= text_height);
	static const l10n_key_t result_message_keys[] = {
		L10N_KEY_RESULT_MESSAGE_SUCCESS,
		L10N_KEY_RESULT_MESSAGE_INPUT_BUFFER_EMPTY,
		L10N_KEY_RESULT_MESSAGE_REGISTER_UNINITIALIZED,
		L10N_KEY_RESULT_MESSAGE_FLAG_UNINITIALIZED,
		L10N_KEY_RESULT_MESSAGE_OUTPUT_VALUE_INCORRECT,
		L10N_KEY_RESULT_MESSAGE_INPUT_VALUES_UNPROCESSED,
		L10N_KEY_RESULT_MESSAGE_CODE_LIMIT_EXCEEDED,
		L10N_KEY_RESULT_MESSAGE_OUTPUT_BUFFER_INCOMPLETE,
		L10N_KEY_RESULT_MESSAGE_VALIDATION_FAILED,
		L10N_KEY_RESULT_MESSAGE_VALIDATION_UNAVAILABLE
	};
	const tx_styled_text_options_t styled_options = {
		.highlight_arch_tokens = true,
		.parse_authoring_prefixes = false,
		.body_color = C_WHITE
	};
	for (int language = L10N_ENGLISH; language <= L10N_SPANISH; language++) {
		for (size_t index = 0;
		     index < sizeof(result_message_keys) / sizeof(result_message_keys[0]);
		     index++) {
			l10n_result_t text = l10n_lookup_key_for_language(
				(l10n_language_t)language, result_message_keys[index]);
			assert(text.status == L10N_OK);
			tx_text_layout_info_t layout_info = {0};
			reset_render_log();
			tx_styled_text_t *message = tx_create_styled_text(
				message_content, text_height, text.text, &styled_options,
				&layout_info);
			assert_rows_valid(message);
			assert(!layout_info.overflowed);
			assert(layout_info.required_rows <= layout_info.visible_rows);
			for (int row = 0; row < message->row_count; row++) {
				assert(message->rows[row].rendered_width <=
				       message_content.w);
			}
			tx_free_styled_text(message);
		}
	}
	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(rr_initialize());
	rr_destroy();
	test_global_message_localization();
	l10n_shutdown();
}

static void test_typewriter_refresh(void)
{
	sc_typewriter_t typewriter = {
		.last_type_ms = 25,
		.type_index = 1,
		.character_count = 1,
		.done = false,
		.texture = test_create_text_tex("A", C_WHITE)
	};
	assert(typewriter.texture != NULL);

	assert(sc_typewriter_refresh(&typewriter, "ÑUEVO", C_WHITE));
	assert(strcmp(last_render, "Ñ") == 0);
	assert(typewriter.last_type_ms == 25);
	assert(typewriter.type_index == strlen("Ñ"));
	assert(typewriter.character_count == 1 && !typewriter.done);

	texture_t *previous = typewriter.texture;
	size_t previous_index = typewriter.type_index;
	fail_next_texture = true;
	assert(!sc_typewriter_refresh(&typewriter, "ÁRBOL", C_WHITE));
	assert(typewriter.texture == previous);
	assert(typewriter.type_index == previous_index);
	assert(typewriter.character_count == 1 && !typewriter.done);

	typewriter.done = true;
	assert(sc_typewriter_refresh(&typewriter, "Árbol", C_WHITE));
	assert(strcmp(last_render, "Árbol") == 0);
	assert(typewriter.type_index == strlen("Árbol"));
	assert(typewriter.character_count == 5 && typewriter.done);

	previous = typewriter.texture;
	assert(!sc_typewriter_refresh(&typewriter, "", C_WHITE));
	assert(typewriter.texture == previous);
	assert(typewriter.type_index == strlen("Árbol"));
	assert(typewriter.character_count == 5 && typewriter.done);
	sc_typewriter_free(&typewriter);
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
	g_font = test_open_production_font();
	assert(g_font != NULL);

	test_production_render_and_measurement();
	test_accented_glyph_semantics();
	test_inverted_punctuation_glyphs();
	test_catalog_utf8_bytes_reach_renderer();
	test_typewriter_refresh();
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
