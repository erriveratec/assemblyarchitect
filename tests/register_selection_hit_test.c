#include <assert.h>
#include <SDL.h>
#include <SDL_ttf.h>

#include "dimensions_dm.h"
#include "draw_dw.h"
#include "localization_l10n.h"
#include "mouse_ms.h"
#include "registers_rg.h"
#include "sdl_config.h"
#include "test_production_font.h"
#include "ui/reset_menu_rm.h"

static btn_t *g_hover_target;
static bool g_target_hover;
static bool g_hover_target_drawn;
static void capture_register_button(btn_t *button, bool blocked, bool hover);

#define bt_draw_btn capture_register_button
#include "../source/registers_rg.c"
#undef bt_draw_btn

static void capture_register_button(btn_t *button, bool blocked, bool hover)
{
	assert(!blocked);
	if (button == g_hover_target) {
		g_target_hover = hover;
		g_hover_target_drawn = true;
	}
}

static reg_t *register_at(int index)
{
	ListNode *node = rg_get_register_list()->first;
	for (int current = 0; current < index; current++) {
		assert(node != NULL);
		node = node->next;
	}
	assert(node != NULL);
	return node->value;
}

static void move_to(int x, int y)
{
	SDL_Event motion = {0};
	motion.type = SDL_MOUSEMOTION;
	motion.motion.x = x;
	motion.motion.y = y;
	ms_mouse_motion_handler(motion);
}

static void release_at(int x, int y)
{
	ms_reset_mouse_values();
	move_to(x, y);
	SDL_Event event = {0};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_PRESSED;
	event.button.x = x;
	event.button.y = y;
	ms_mouse_button_handler(event);
	event.type = SDL_MOUSEBUTTONUP;
	event.button.state = SDL_RELEASED;
	ms_mouse_button_handler(event);
}

static void assert_selects(reg_t *reg, int x, int y)
{
	release_at(x, y);
	assert(rg_chk_rel_in_reg());
	operand_t *operand = rg_create_sel_reg_op();
	assert(operand != NULL && operand->id == reg->id);
	assert(operand->b->r.x == reg->b->r.x &&
	       operand->b->r.y == reg->b->r.y &&
	       operand->b->r.w == reg->b->r.w &&
	       operand->b->r.h == reg->b->r.h);
	cl_destroy_operand(operand);
}

static void assert_no_selection(int x, int y)
{
	release_at(x, y);
	assert(!rg_chk_rel_in_reg());
	assert(rg_create_sel_reg_op() == NULL);
}

static void assert_hover(reg_t *reg, int x, int y, bool expected)
{
	g_hover_target = reg->b;
	g_hover_target_drawn = false;
	move_to(x, y);
	rg_draw_registers(0.0f);
	assert(g_hover_target_drawn);
	assert(g_target_hover == expected);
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
	assert(rm_init_rst_menu());

	ms_init_mouse();
	rg_set_register_box((SDL_Rect){.x = 1400, .y = 100, .w = 250, .h = 400});
	create_register_list();
	rg_add_register_to_list(RAX);
	rg_add_register_to_list(RBX);
	rg_update_register_box_position();
	rg_init_flag_and_vboxes();

	reg_t *first = register_at(0);
	reg_t *second = register_at(1);
	SDL_Rect first_value = first->value.box;
	SDL_Rect first_label = first->b->r;
	SDL_Rect second_value = second->value.box;
	SDL_Rect second_label = second->b->r;

	assert_selects(first, first_value.x + first_value.w / 2,
	               first_value.y + first_value.h / 2);
	assert_selects(first, first_label.x + first_label.w / 2,
	               first_label.y + first_label.h / 2);

	SDL_Rect first_hit = {0};
	SDL_UnionRect(&first_value, &first_label, &first_hit);
	assert(first_hit.w > 0 && first_hit.h > 0);
	int first_center_x = first_hit.x + first_hit.w / 2;
	int first_seam_y = first_value.y + first_value.h;
	assert_selects(first, first_center_x, first_seam_y);
	assert_selects(first, first_label.x + (first_value.x - first_label.x) / 2,
	               first_label.y + first_label.h / 2);
	assert_hover(first, first_label.x + (first_value.x - first_label.x) / 2,
	             first_label.y + first_label.h / 2, true);
	assert_hover(first, first_center_x, first_seam_y, true);

	SDL_Rect second_hit = {0};
	SDL_UnionRect(&second_value, &second_label, &second_hit);
	assert(second_hit.w > 0 && second_hit.h > 0);
	SDL_Rect actual_first_hit = get_register_hit_rect(first);
	SDL_Rect actual_second_hit = get_register_hit_rect(second);
	assert(SDL_RectEquals(&actual_first_hit, &first_hit));
	assert(SDL_RectEquals(&actual_second_hit, &second_hit));
	assert(!SDL_HasIntersection(&first_hit, &second_hit));
	assert(second_hit.y > first_hit.y + first_hit.h);
	int gap_y = first_hit.y + first_hit.h +
		(second_hit.y - (first_hit.y + first_hit.h)) / 2;
	assert_no_selection(first_center_x, gap_y);
	assert_no_selection(first_hit.x - 1, first_hit.y + first_hit.h / 2);
	SDL_Rect register_panel = rg_get_register_box();
	assert_no_selection(register_panel.x - 1, first_hit.y + first_hit.h / 2);
	assert_selects(second, second_hit.x + second_hit.w / 2,
	               second_value.y + second_value.h);

	assert_no_selection(first_hit.x, first_hit.y + first_hit.h / 2);
	assert_no_selection(first_hit.x + first_hit.w,
	                   first_hit.y + first_hit.h / 2);

	ms_reset_mouse_values();
	move_to(first_center_x, first_seam_y);
	assert(!rg_chk_rel_in_reg());
	SDL_Event press = {0};
	press.type = SDL_MOUSEBUTTONDOWN;
	press.button.button = SDL_BUTTON_LEFT;
	press.button.state = SDL_PRESSED;
	press.button.x = first_center_x;
	press.button.y = first_seam_y;
	ms_mouse_button_handler(press);
	assert(!rg_chk_rel_in_reg());

	release_at(first_center_x, first_seam_y);
	rm_set_rst_menu(true);
	assert(sb_chk_rst_esc_menu_active());
	assert(!rg_chk_rel_in_reg());
	rm_set_rst_menu(false);

	assert(SDL_RectEquals(&first->value.box, &first_value));
	assert(SDL_RectEquals(&first->b->r, &first_label));
	assert(SDL_RectEquals(&second->value.box, &second_value));
	assert(SDL_RectEquals(&second->b->r, &second_label));

	SDL_Rect register_box = rg_get_register_box();
	register_box.h += 20;
	rg_set_register_box(register_box);
	rg_update_register_box_position();
	assert(first->value.box.y != first_value.y);
	SDL_Rect moved_hit = get_register_hit_rect(first);
	SDL_Rect expected_moved_hit = {0};
	SDL_UnionRect(&first->value.box, &first->b->r, &expected_moved_hit);
	assert(SDL_RectEquals(&moved_hit, &expected_moved_hit));
	assert_selects(first, moved_hit.x + moved_hit.w / 2,
	               first->value.box.y + first->value.box.h);

	rg_destroy_register_list();
	create_register_list();
	assert_no_selection(first_center_x, first_seam_y);
	rg_destroy_register_list();
	rg_destroy_value_boxes();
	rm_destroy_rst_menu();
	l10n_shutdown();
	TTF_CloseFont(g_font);
	g_font = NULL;
	SDL_DestroyRenderer(g_renderer);
	SDL_FreeSurface(g_screen);
	g_renderer = NULL;
	g_screen = NULL;
	TTF_Quit();
	SDL_Quit();
	return 0;
}
