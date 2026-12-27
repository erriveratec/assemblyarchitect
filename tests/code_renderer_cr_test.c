#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "code_renderer_cr.h"
#include "code_line_cl.h"
#include "sdl_config.h"

static void destroy_line(code_line_t *line)
{
	free(line->ins);
	free(line->op1);
	free(line->op2);
	free(line);
}

static void test_non_mutation(void)
{
	code_program_t *program = cp_create(destroy_line);
	assert(program != NULL);
	code_line_t *line = calloc(1, sizeof(*line));
	assert(line != NULL);
	line->ins = calloc(1, sizeof(*line->ins));
	assert(line->ins != NULL);
	line->ins->id = LABEL;
	line->state = COMPLETE;
	line->label_identity = 37;
	assert(cp_insert(program, 0, line) == CP_OK);
	code_line_t *saved_line = cp_get(program, 0);
	int saved_state = line->state;
	uint64_t saved_identity = line->label_identity;
	cr_assets_t assets = {0};
	cr_visual_state_t visual_state = {0};
	cr_draw_code_lines(program, &assets, NULL, &visual_state, 0, false);
	cr_draw_line_numbers(program, &assets, 0, 0, 1, 1);
	assert(cp_get(program, 0) == saved_line);
	assert(line->state == saved_state);
	assert(line->label_identity == saved_identity);
	cp_destroy(program);
}

static void assert_pixel(int x, int y, SDL_Color color)
{
	Uint8 pixel[4];
	SDL_Rect point = {.x = x, .y = y, .w = 1, .h = 1};
	assert(SDL_RenderReadPixels(
		g_renderer, &point, SDL_PIXELFORMAT_RGBA32, pixel, sizeof(pixel)) == 0);
	if (pixel[0] != color.r || pixel[1] != color.g || pixel[2] != color.b) {
		fprintf(stderr, "Pixel (%d, %d): got (%u, %u, %u), expected (%u, %u, %u)\n",
		        x, y, pixel[0], pixel[1], pixel[2], color.r, color.g, color.b);
	}
	assert(pixel[0] == color.r && pixel[1] == color.g && pixel[2] == color.b);
}

static void keep_fixture_line(code_line_t *line)
{
	(void)line;
}

static void test_content_clip(void)
{
	assert(SDL_Init(0) == 0);
	SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(
		0, 100, 80, 32, SDL_PIXELFORMAT_RGBA32);
	assert(surface != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(surface);
	assert(g_renderer != NULL);
	const SDL_Rect viewport = {.x = 7, .y = 5, .w = 90, .h = 75};
	const SDL_Rect frame = {.x = 10, .y = 10, .w = 72, .h = 40};
	const int border = 3;
	const SDL_Rect interior = {
		.x = frame.x + border, .y = frame.y + border,
		.w = frame.w - 2 * border, .h = frame.h - 2 * border
	};
	const int bottom = interior.y + interior.h;
	assert(SDL_RenderSetViewport(g_renderer, &viewport) == 0);

	texture_t ink = {.w = 12, .h = 12};
	ink.texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA32,
	                                SDL_TEXTUREACCESS_STATIC, ink.w, ink.h);
	assert(ink.texture != NULL);
	Uint32 pixels[12 * 12];
	for (size_t i = 0; i < sizeof(pixels) / sizeof(pixels[0]); i++) {
		pixels[i] = UINT32_MAX;
	}
	assert(SDL_UpdateTexture(ink.texture, NULL, pixels, ink.w * sizeof(*pixels)) == 0);
	btn_t opcode = {.r = {27, bottom - 4, 12, 12}, .t = &ink, .enabled = true};
	btn_t operand = {.r = {41, bottom - 4, 12, 12}, .t = &ink, .enabled = true};
	instruction_t ins = {.id = MOV, .b = &opcode};
	operand_t op = {.b = &operand};
	code_line_t line = {.ins = &ins, .op1 = &op, .state = COMPLETE};
	code_program_t *program = cp_create(keep_fixture_line);
	assert(program != NULL && cp_insert(program, 0, &line) == CP_OK);
	texture_t *numbers[] = {NULL, &ink};
	cr_assets_t assets = {.comma = &ink, .line_numbers = numbers, .line_number_count = 2};
	/* Scrolled header content straddles the top border. */
	tx_text_fragment_t fragment = {.texture = &ink};
	tx_styled_row_t row = {.fragments = &fragment, .fragment_count = 1,
	                       .rendered_width = ink.w};
	tx_styled_text_t challenge = {.rows = &row, .row_count = 1};
	const SDL_Rect text_box = {.x = 27, .y = frame.y - 6, .w = ink.w, .h = ink.h};
	const SDL_Rect scroll_box = {.x = 41, .y = frame.y - 6};

	for (int pass = 0; pass < 2; pass++) {
		assert(SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255) == 0);
		assert(SDL_RenderClear(g_renderer) == 0);
		const SDL_Rect parent = {.x = 24, .y = 0, .w = 65, .h = 70};
		assert(SDL_RenderSetClipRect(g_renderer, pass == 0 ? NULL : &parent) == 0);
		int y = bottom - (pass == 0 ? 4 : 8);
		opcode.r.y = operand.r.y = y;
		cr_draw_code_window_presentation(
			program, &assets, NULL, NULL, 29, true, frame, interior,
			scroll_box, text_box, &ink, &challenge, false, false, 0.0f,
			NULL, NULL, interior.x, y, 16, 12, 12, 12, border, 0, 0);
		assert(SDL_RenderIsClipEnabled(g_renderer) == (pass != 0));
		if (pass != 0) {
			SDL_Rect restored;
			SDL_RenderGetClipRect(g_renderer, &restored);
			assert(SDL_RectEquals(&parent, &restored));
		}

		/* Readback coordinates include the renderer viewport offset. */
		int row_y = viewport.y + bottom - 1;
		assert_pixel(viewport.x + 30, row_y, C_LIGHTGREY);
		assert_pixel(viewport.x + 45, row_y, C_LIGHTGREY);
		assert_pixel(viewport.x + 60, row_y, C_WHITE);
		assert_pixel(viewport.x + 16, row_y, pass == 0 ? C_WHITE : C_BLACK);
		assert_pixel(viewport.x + 30, row_y + 1, C_GREY);
		assert_pixel(viewport.x + 30, viewport.y + frame.y + frame.h, C_BLACK);
		assert_pixel(viewport.x + 30, viewport.y + bottom - 6,
		             pass == 0 ? C_BLACK : C_LIGHTGREY);
		/* Challenge text (x 27) and stage title (x 41) stop at the interior. */
		for (int x = 33; x <= 45; x += 12) {
			assert_pixel(viewport.x + x, viewport.y + frame.y - 2, C_BLACK);
			assert_pixel(viewport.x + x, viewport.y + frame.y + 1, C_GREY);
			assert_pixel(viewport.x + x, viewport.y + interior.y, C_WHITE);
		}
	}

	cp_destroy(program);
	SDL_DestroyTexture(ink.texture);
	SDL_DestroyRenderer(g_renderer);
	g_renderer = NULL;
	SDL_FreeSurface(surface);
	SDL_Quit();
}

int main(void)
{
	test_non_mutation();
	test_content_clip();
	puts("code renderer tests passed");
	return 0;
}
