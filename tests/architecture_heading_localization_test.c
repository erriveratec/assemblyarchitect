#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <SDL.h>
#include <SDL_ttf.h>

#include "aux.h"
#include "arrow_ar.h"
#include "draw_dw.h"
#include "dimensions_dm.h"
#include "immediates_im.h"
#include "instruction_layout_il.h"
#include "instruction_window_iw.h"
#include "localization_l10n.h"
#include "registers_rg.h"
#include "sdl_config.h"
#include "test_production_font.h"
#include "ui/typography_ty.h"

static texture_t *(*create_text_texture)(const char *, SDL_Color) =
	dw_create_text_tex;
static size_t texture_creation_count;
static bool fail_next_texture;
static long texture_creations_before_failure = -1;
static char last_created_text[128];

static texture_t *test_create_text_texture(const char *text, SDL_Color color)
{
	texture_creation_count++;
	snprintf(last_created_text, sizeof(last_created_text), "%s",
	         text != NULL ? text : "");
	if (fail_next_texture || texture_creations_before_failure == 0) {
		fail_next_texture = false;
		texture_creations_before_failure = -1;
		return NULL;
	}
	if (texture_creations_before_failure > 0) {
		texture_creations_before_failure--;
	}
	return create_text_texture(text, color);
}

#define dw_create_text_tex test_create_text_texture
#include "../source/registers_rg.c"
#include "../source/immediates_im.c"
#include "../source/instruction_window_iw.c"
#undef dw_create_text_tex
#include "../source/arrow_ar.c"

static texture_t register_arrow_texture;
static texture_t immediate_arrow_texture;

static void assert_texture_width(const char *text, int height, int actual_width)
{
	texture_t *measurement = dw_create_text_tex(text, C_WHITE);
	assert(measurement != NULL);
	assert(ax_get_texture_w_fit_h(height, measurement) == actual_width);
	dw_free_texture(measurement);
}

static void assert_current_heading_geometry(void)
{
	l10n_result_t registers = l10n_lookup_key(
		L10N_KEY_PANEL_REGISTERS_HEADING);
	l10n_result_t immediates = l10n_lookup_key(
		L10N_KEY_PANEL_IMMEDIATES_HEADING);
	l10n_result_t instructions = l10n_lookup_key(
		L10N_KEY_PANEL_INSTRUCTIONS_HEADING);
	assert(registers.text != NULL && immediates.text != NULL &&
	       instructions.text != NULL);

	SDL_Rect register_heading = rg_get_heading_bounds();
	SDL_Rect register_panel = rg_get_register_box();
	SDL_Rect input_value = rg_get_input_value_box_bounds();
	assert(register_heading.x >= register_panel.x);
	assert(register_heading.x + register_heading.w <=
	       register_panel.x + register_panel.w);
	assert(register_heading.h == ty_stage_label_height());
	assert(register_heading.y + register_heading.h == rg_get_register_box().y);
	assert(register_heading.x + register_heading.w <= input_value.x ||
	       input_value.x + input_value.w <= register_heading.x);
	assert_texture_width(registers.text, register_heading.h,
	                     register_heading.w);

	SDL_Rect immediate_grid = im_get_grid_bounds();
	SDL_Rect immediate_heading = im_get_label_bounds();
	assert(immediate_heading.y == immediate_grid.y + immediate_grid.h);
	assert(immediate_heading.h == ty_stage_label_height());
	assert(abs(2 * immediate_heading.x + immediate_heading.w -
	           (2 * immediate_grid.x + immediate_grid.w)) <= 1);
	assert_texture_width(immediates.text, immediate_heading.h,
	                     immediate_heading.w);

	SDL_Rect instruction_panel = il_get_initial_instruction_bounds();
	SDL_Rect instruction_heading = iw_get_heading_bounds();
	assert(instruction_heading.w > 0 && instruction_heading.h > 0);
	assert(instruction_heading.w <= instruction_panel.w);
	assert(instruction_heading.x == instruction_panel.x);
	assert(instruction_heading.y + instruction_heading.h == instruction_panel.y);
	texture_t *instruction_measurement =
		dw_create_text_tex(instructions.text, C_WHITE);
	assert(instruction_measurement != NULL);
	int expected_instruction_height = ty_stage_label_height();
	int expected_instruction_width = ax_get_texture_w_fit_h(
		expected_instruction_height, instruction_measurement);
	if (expected_instruction_width > instruction_panel.w) {
		expected_instruction_height = instruction_panel.w *
			expected_instruction_height / expected_instruction_width;
		expected_instruction_width = ax_get_texture_w_fit_h(
			expected_instruction_height, instruction_measurement);
	}
	assert(instruction_heading.w == expected_instruction_width);
	assert(instruction_heading.h == expected_instruction_height);
	dw_free_texture(instruction_measurement);
}

static void assert_heading_arrow_anchors(void)
{
	SDL_Rect register_heading = rg_get_heading_bounds();
	SDL_Rect immediate_heading = im_get_label_bounds();
	ar_display_arrow(AR_REG, (float)dw_get_animation_limit());
	ar_display_arrow(AR_IMM_UP, (float)dw_get_animation_limit());
	assert(g_arrow_regs.box.x + g_arrow_regs.box.w / 2 ==
	       register_heading.x + register_heading.w / 2);
	assert(g_arrow_imm_up.box.x + g_arrow_imm_up.box.w / 2 ==
	       immediate_heading.x + immediate_heading.w / 2);
}

static void assert_preserved_gameplay_state(List *register_list,
	                                         SDL_Rect instruction_rect,
	                                         vb_value_box_t immediate,
	                                         vb_value_box_t register_value,
	                                         vb_value_box_t zero_flag)
{
	assert(rg_get_register_list() == register_list);
	assert(List_count(register_list) == 1);
	vb_value_box_t current_register = rg_get_register_value_box_by_id(RAX);
	assert(current_register.value == register_value.value);
	assert(SDL_RectEquals(&current_register.box, &register_value.box));
	vb_value_box_t current_immediate =
		im_get_imm_value_box_by_id(IMMUP0);
	assert(current_immediate.value == immediate.value);
	assert(SDL_RectEquals(&current_immediate.box, &immediate.box));
	vb_value_box_t current_flag = rg_get_flag_value_box_by_id(ZF);
	assert(current_flag.value == zero_flag.value);
	assert(SDL_RectEquals(&current_flag.box, &zero_flag.box));
	SDL_Rect current_instruction_rect = iw_get_instruction_rect_by_pos(0);
	assert(SDL_RectEquals(&current_instruction_rect, &instruction_rect));
	assert(iw_get_instruction_list_size() == 1);
	assert(im_are_imm_up_available());
	assert(im_are_immediates_highlighted());
	float progress = 0.0f;
	assert(rg_get_register_highlight_progress(
		&progress, (float)dw_get_animation_limit()));
	assert(rg_get_zero_flag_highlight_progress(
		&progress, (float)dw_get_animation_limit()));
}

static void assert_failed_refresh_preserves_heading(bool (*refresh)(void),
	                                                texture_t **texture)
{
	texture_t *previous = *texture;
	size_t before = texture_creation_count;
	fail_next_texture = true;
	assert(!refresh());
	assert(texture_creation_count == before + 1);
	assert(*texture == previous);
	assert(!refresh());
	assert(texture_creation_count == before + 1);
	assert(*texture == previous);
}

int main(void)
{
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
	assert(l10n_init("data/locales/en.cfg", "data/locales/es.cfg") == L10N_OK);

	assert(iw_init_ins_box());
	assert(rg_init_reg_texture());
	assert(im_init_imm_assets());
	register_arrow_texture = (texture_t){
		.w = 45,
		.h = 45,
		.texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA8888,
		                             SDL_TEXTUREACCESS_STATIC, 45, 45)
	};
	immediate_arrow_texture = (texture_t){
		.w = 45,
		.h = 45,
		.texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA8888,
		                             SDL_TEXTUREACCESS_STATIC, 45, 45)
	};
	assert(register_arrow_texture.texture != NULL);
	assert(immediate_arrow_texture.texture != NULL);
	g_reg_arrow = &register_arrow_texture;
	g_imm_up_arrow = &immediate_arrow_texture;
	rg_set_register_box((SDL_Rect){.x = 300, .y = 500, .w = 250, .h = 400});
	create_register_list();
	rg_add_register_to_list(RAX);
	iw_create_instruction_list();
	iw_add_instruction_to_list(MOV);
	rg_init_flag_and_vboxes();

	vb_value_box_t register_value = rg_get_register_value_box_by_id(RAX);
	register_value.value = 42;
	register_value.t = dw_create_text_tex("42", C_WHITE);
	assert(register_value.t != NULL);
	rg_set_register_value_box(RAX, register_value);
	vb_value_box_t zero_flag = rg_get_flag_value_box_by_id(ZF);
	zero_flag.value = 1;
	rg_set_flag_value_box(ZF, zero_flag);
	vb_value_box_t immediate = im_get_imm_value_box_by_id(IMMUP0);
	List *register_list = rg_get_register_list();
	SDL_Rect instruction_rect = iw_get_instruction_rect_by_pos(0);

	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_REGISTERS_HEADING).text, "Registers") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_IMMEDIATES_HEADING).text, "Immediates") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_INSTRUCTIONS_HEADING).text, "Instructions") == 0);
	assert_current_heading_geometry();

	rg_set_register_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	rg_set_zero_flag_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	im_set_highlight_source(UI_HIGHLIGHT_SOURCE_TUTORIAL, true);
	im_set_imm_up_avail(true);
	ar_init_arrow(AR_REG);
	ar_init_arrow(AR_IMM_UP);
	assert_heading_arrow_anchors();
	uint64_t revision = l10n_revision();
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(l10n_revision() != revision);
	assert(rg_refresh_heading());
	assert(im_refresh_heading());
	assert(iw_refresh_heading());
	assert(strcmp(last_created_text, "Instrucciones") == 0);
	assert_current_heading_geometry();
	assert_preserved_gameplay_state(register_list, instruction_rect, immediate,
	                                register_value, zero_flag);

	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_REGISTERS_HEADING).text, "Registros") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_IMMEDIATES_HEADING).text, "Inmediatos") == 0);
	assert(strcmp(l10n_lookup_key(
		L10N_KEY_PANEL_INSTRUCTIONS_HEADING).text, "Instrucciones") == 0);
	assert_heading_arrow_anchors();
	size_t same_language_count = texture_creation_count;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(rg_refresh_heading());
	assert(im_refresh_heading());
	assert(iw_refresh_heading());
	assert(texture_creation_count == same_language_count);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(rg_refresh_heading() && im_refresh_heading() && iw_refresh_heading());
	texture_t *english_register_heading = g_reg_text;
	texture_t *english_immediate_heading = g_imm_txt;
	texture_t *english_instruction_heading = instructions_text;
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert_failed_refresh_preserves_heading(rg_refresh_heading, &g_reg_text);
	assert_failed_refresh_preserves_heading(im_refresh_heading, &g_imm_txt);
	assert_failed_refresh_preserves_heading(iw_refresh_heading,
	                                        &instructions_text);
	assert(g_reg_text == english_register_heading);
	assert(g_imm_txt == english_immediate_heading);
	assert(instructions_text == english_instruction_heading);

	assert(l10n_set_language(L10N_ENGLISH) == L10N_OK);
	assert(rg_refresh_heading() && im_refresh_heading() && iw_refresh_heading());
	assert(l10n_set_language(L10N_SPANISH) == L10N_OK);
	assert(rg_refresh_heading() && im_refresh_heading() && iw_refresh_heading());
	assert_current_heading_geometry();
	assert_preserved_gameplay_state(register_list, instruction_rect, immediate,
	                                register_value, zero_flag);

	assert(SDL_RenderClear(g_renderer) == 0);
	iw_draw_ins_box();
	im_draw_imm((float)dw_get_animation_limit());
	rg_draw_registers((float)dw_get_animation_limit());

	iw_destroy_instruction_list();
	iw_destroy_ins_box();
	iw_destroy_ins_box();
	rg_destroy_register_list();
	rg_destroy_value_boxes();
	rg_destroy_value_boxes();
	rg_destroy_reg_texture();
	rg_destroy_reg_texture();
	im_destroy_imm_assets();
	im_destroy_imm_assets();
	SDL_DestroyTexture(register_arrow_texture.texture);
	SDL_DestroyTexture(immediate_arrow_texture.texture);
	assert(!iw_refresh_heading());
	assert(!rg_refresh_heading());
	assert(!im_refresh_heading());

	fail_next_texture = true;
	assert(!iw_init_ins_box());
	assert(iw_init_ins_box());
	iw_destroy_ins_box();
	fail_next_texture = true;
	assert(!rg_init_reg_texture());
	assert(rg_init_reg_texture());
	rg_destroy_reg_texture();
	texture_creations_before_failure = 1;
	assert(!im_init_imm_assets());
	assert(im_init_imm_assets());
	im_destroy_imm_assets();

	iw_destroy_ins_box();
	rg_destroy_reg_texture();
	im_destroy_imm_assets();
	l10n_shutdown();
	TTF_CloseFont(g_font);
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	TTF_Quit();
	SDL_Quit();
	puts("Architecture heading localization tests passed");
	return 0;
}
