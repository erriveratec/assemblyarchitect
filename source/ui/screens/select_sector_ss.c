
#include <stdbool.h>
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dimensions_dm.h"
#include "draw_dw.h"
#include "levels_lv.h"
#include "file_fl.h"
#include "stages.h"
#include "aux.h"
#include "stage_buttons_sb.h"
#include "storage/save_sv.h"
#include "ui/escape_menu_em.h"
#include "media/audio_au.h"
#include "localization_l10n.h"
#include "ui/screens/screen_common_sc.h"

static const Uint32 SECTOR_BTN_SPACING = 60;
static const Uint32 FIRST_BTN_OFS = 3;
static const Uint32 SMALL_SEPARATOR_H = 2;
static const Uint32 BIG_SEPARATOR_H = 6;
static const Uint32 SECTOR_TITLE_SEPARATOR = 24;


static bool create_sector_btns(btn_t **btns, bool *levels,
	                           btn_t *const *previous, const char *heading,
	                           l10n_language_t language);
static bool refresh_sector_assets(btn_t **btns, bool *levels,
	                             sc_typewriter_t *title,
	                             const char *heading,
	                             l10n_language_t language);
static void destroy_sector_btns(btn_t **btns);
static int get_sector_btn_spacing(void);
static SDL_Rect get_sector_btn_box(const char *heading);
static SDL_Rect get_upper_separator(const char *heading);
static int get_fst_btn_ofs(void);
static SDL_Rect get_sector_separator(const char *heading);
static bool calculate_sector_bounds(SDL_Rect container, int canvas_width,
	                                int canvas_height,
	                                const int widths[5],
	                                SDL_Rect bounds[5]);


/* Function: get_sector_separator
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the sector separator
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_sector_separator(const char *heading)
{

	SDL_Rect r = get_sector_btn_box(heading);
	SDL_Rect b;
	b.w = sc_get_selection_title_bounds(heading).w;
	b.h = SMALL_SEPARATOR_H;
	b.x = sc_get_selection_title_bounds(heading).x;
	b.y = r.y + r.h + get_sector_btn_spacing()/2;
	
	return b;
}

/* Function: get_fst_btn_ofs
 * -----------------------------------------------------------------------------
 * Returns the spacing define for each of the buttons of the sector selection
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	int with the ammount of spacing
 */
static int get_fst_btn_ofs(void)
{
	return FIRST_BTN_OFS;
}

/* Function: get_upper_separator
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the upper separator o select sector
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_upper_separator(const char *heading)
{
	int logical_width = dm_get_logical_width();

	SDL_Rect r = sc_get_selection_title_bounds(heading);
	SDL_Rect b;
	b.w = logical_width*3/4;
	b.h = BIG_SEPARATOR_H;
	b.x = logical_width/8;
	b.y = r.y + r.h + (int)SECTOR_TITLE_SEPARATOR;
	return b;
}

/* Function: get_sector_btn_box
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the upper separator o select sector
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_sector_btn_box(const char *heading)
{
	int logical_width = dm_get_logical_width();

	SDL_Rect b;
	b.w = logical_width*2/3;
	b.h = sc_get_selection_subtitle_height();
	b.x = sc_get_selection_title_bounds(heading).x;
	b.y = get_upper_separator(heading).y + get_sector_btn_spacing()
	     + get_fst_btn_ofs(); 
	return b;
}


/* Function: get_sector_btn_spacing
 * -----------------------------------------------------------------------------
 * Returns the spacing define for each of the buttons of the sector selection
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	int with the ammount of spacing
 */
static int get_sector_btn_spacing(void)
{
	return SECTOR_BTN_SPACING;
}


/* Function: create_sector_btns
 * -----------------------------------------------------------------------------
 * Creates the corresponding sector buttons
 * 	
 * Arguments:
 * 	Pointer of pointer of the buttons
 *
 * Return:
 *	Void.
 */
static bool create_sector_btns(btn_t **btns, bool *levels,
	                           btn_t *const *previous, const char *heading,
	                           l10n_language_t language)
{
	assert(btns != NULL && "The buttons pointer is NULL");
	btn_t *replacement[5] = {0};
	texture_t *textures[5] = {0};
	int natural_widths[5] = {0};
	SDL_Rect bounds[5] = {0};
	const int sector_unlock_levels[5] = {
		0, LV_SECTOR_1_START, LV_SECTOR_2_START,
		LV_SECTOR_3_START, LV_SECTOR_4_START
	};
	assert(levels != NULL && "The sector level state is NULL");
	SDL_Rect container = get_sector_btn_box(heading);
	int canvas_width = dm_get_logical_width();
	int canvas_height = dm_get_logical_height();

	for (unsigned int index = 0; index < 5; index++) {
		l10n_key_t key = l10n_sector_name_key(index);
		const char *name = NULL;
		char label[512];
		if (key == L10N_KEY_COUNT ||
		    !sc_lookup_text_for_language(language, key, &name)) {
			goto failure;
		}
		int length = snprintf(label, sizeof(label), "[%02u] %s", index, name);
		if (length < 0 || (size_t)length >= sizeof(label)) {
			SDL_Log("Localized sector name %u exceeds its display buffer", index);
			goto failure;
		}

		textures[index] = dw_create_text_tex(label, C_WHITE);
		if (textures[index] == NULL) {
			SDL_Log("Could not create localized sector texture %u", index);
			goto failure;
		}
		if (textures[index]->w <= 0 || textures[index]->h <= 0 ||
		    container.h <= 0 ||
		    textures[index]->w > INT_MAX / container.h) {
			SDL_Log("Could not measure localized sector texture %u", index);
			goto failure;
		}
		natural_widths[index] =
			ax_get_texture_w_fit_h(container.h, textures[index]);
		if (natural_widths[index] <= 0) {
			SDL_Log("Could not measure localized sector texture %u", index);
			goto failure;
		}
	}

	if (!calculate_sector_bounds(container, canvas_width, canvas_height,
	                             natural_widths, bounds)) {
		SDL_Log("Localized sector list does not fit the logical canvas");
		goto failure;
	}

	for (unsigned int index = 0; index < 5; index++) {
		replacement[index] = bt_create_btn(bounds[index], textures[index]);
		if (replacement[index] == NULL) {
			SDL_Log("Could not allocate sector button %u", index);
			goto failure;
		}
		textures[index] = NULL;

		if (previous != NULL && previous[index] != NULL) {
			replacement[index]->enabled = previous[index]->enabled;
			replacement[index]->hovered = previous[index]->hovered;
			replacement[index]->animated = previous[index]->animated;
			replacement[index]->anim_dir = previous[index]->anim_dir;
			replacement[index]->anim_state = previous[index]->anim_state;
			replacement[index]->rect = previous[index]->rect;
		} else if (index > 0) {
			replacement[index]->enabled =
				levels[sector_unlock_levels[index]] != false;
		}
	}

	for (size_t index = 0; index < 5; index++) {
		btns[index] = replacement[index];
	}
	return true;

failure:
	for (size_t index = 0; index < 5; index++) {
		dw_free_texture(textures[index]);
	}
	destroy_sector_btns(replacement);
	return false;
}

static bool calculate_sector_bounds(SDL_Rect container, int canvas_width,
	                                int canvas_height, const int widths[5],
	                                SDL_Rect bounds[5])
{
	if (widths == NULL || bounds == NULL || canvas_width <= 0 ||
	    canvas_height <= 0 || container.y < 0 || container.h <= 0) {
		return false;
	}

	int maximum_width = 0;
	for (size_t index = 0; index < 5; index++) {
		if (widths[index] <= 0 || widths[index] > canvas_width) {
			return false;
		}
		if (widths[index] > maximum_width) {
			maximum_width = widths[index];
		}
	}

	int64_t vertical_step = (int64_t)container.h + get_sector_btn_spacing();
	int64_t list_left = ((int64_t)canvas_width - maximum_width) / 2;
	for (size_t index = 0; index < 5; index++) {
		int64_t y = (int64_t)container.y + (int64_t)index * vertical_step;
		if (y < 0 || y + container.h > canvas_height ||
		    y > INT_MAX || list_left > INT_MAX) {
			return false;
		}
		bounds[index] = (SDL_Rect){
			.x = (int)list_left,
			.y = (int)y,
			.w = widths[index],
			.h = container.h
		};
	}
	return true;
}

static void destroy_sector_btns(btn_t **btns)
{
	if (btns == NULL) {
		return;
	}
	for (size_t index = 0; index < 5; index++) {
		if (btns[index] != NULL) {
			bt_destroy_button(btns[index]);
			btns[index] = NULL;
		}
	}
}

static bool refresh_sector_assets(btn_t **btns, bool *levels,
	                             sc_typewriter_t *title,
	                             const char *heading,
	                             l10n_language_t language)
{
	btn_t *replacement[5] = {0};
	if (!create_sector_btns(replacement, levels, btns, heading, language)) {
		return false;
	}

	const char *localized_heading = NULL;
	if (!sc_lookup_text_for_language(language,
	                                 L10N_KEY_SCREEN_SECTOR_HEADING,
	                                 &localized_heading) ||
	    !sc_typewriter_refresh(title, localized_heading, C_SILVERGREY)) {
		destroy_sector_btns(replacement);
		SDL_Log("Could not refresh sector-selection heading");
		return false;
	}

	btn_t *previous[5];
	for (size_t index = 0; index < 5; index++) {
		previous[index] = btns[index];
		btns[index] = replacement[index];
		replacement[index] = NULL;
	}
	destroy_sector_btns(previous);
	return true;
}

/* Function: stage_select_sector
 * -----------------------------------------------------------------------------
 * Displays the sections available for the player to choose
 * 	
 * Arguments:
 * 	None.
 *
 * Return:
 *	The number of the level selected, if not valid press was performed
 *	the number of the select label stage will be returned.
 */
int stage_select_sector_ss(void)
{

	static bool level_initialized = false;
	static bool player_levels[LV_LEVEL_QUANTITY];
	static btn_t *sectors[5];	
	static uint64_t cached_revision;
	static uint64_t attempted_revision;
	static l10n_language_t cached_language = L10N_ENGLISH;
	int ret_val = LV_SELECT_SECTOR;

	static sc_fx_t fx_state = {0};
	static sc_typewriter_t title = {0};
    
    Uint64 cur_time = SDL_GetTicks64();
	uint64_t revision = l10n_revision();

	if (level_initialized == false){
		if (revision == 0 || attempted_revision == revision) {
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_PLAYER_SCREEN;
			}
			return ret_val;
		}
		attempted_revision = revision;
		sv_load_architect(g_player, player_levels);
		const char *heading = NULL;
		if (!sc_lookup_text(L10N_KEY_SCREEN_SECTOR_HEADING, &heading) ||
		    !create_sector_btns(sectors, player_levels, NULL, heading,
		                        l10n_current_language())) {
			destroy_sector_btns(sectors);
			SDL_Log("Could not initialize sector-selection assets for localization revision %llu",
			        (unsigned long long)revision);
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_PLAYER_SCREEN;
			}
			return ret_val;
		}
		level_initialized = true;
		cached_revision = revision;
		cached_language = l10n_current_language();
		sc_typewriter_reset(&title);
		sc_fx_init(&fx_state, cur_time);
	}

	if (cached_revision != revision && attempted_revision != revision) {
		attempted_revision = revision;
		const char *new_heading = NULL;
		if (sc_lookup_text(L10N_KEY_SCREEN_SECTOR_HEADING, &new_heading) &&
		    refresh_sector_assets(sectors, player_levels, &title, new_heading,
		                         l10n_current_language())) {
			cached_revision = revision;
			cached_language = l10n_current_language();
		} else {
			SDL_Log("Could not refresh sector-selection assets for localization revision %llu",
			        (unsigned long long)revision);
		}
	}

	const char *heading = NULL;
	if (!sc_lookup_text_for_language(cached_language,
	                                 L10N_KEY_SCREEN_SECTOR_HEADING,
	                                 &heading)) {
		return ret_val;
	}
	sc_fx_update_render(&fx_state, cur_time);

	SDL_Rect b = sc_get_selection_title_bounds(heading);
	sc_typewriter_update(&title,
										 cur_time, 
										 b, 
										 heading,
										 C_SILVERGREY);  
	if (title.texture != NULL){
		dw_draw_texture_fit_h(b, title.texture);
	}
	
	dw_draw_filled_rectangle(get_upper_separator(heading), C_SHADOWGREY,
	                         C_SHADOWGREY);
	sb_draw_ret_btn();
	
	SDL_Rect sep = get_sector_separator(heading);
	for (int i = 0; i < 5; i++){
		bt_draw_btn(sectors[i], em_get_escape_state(), false);
		dw_draw_filled_rectangle(sep, C_SHADOWGREY, C_SHADOWGREY);
		sep.y += get_sector_btn_box(heading).h + get_sector_btn_spacing();
	}
	
	bool clear_stage = false;
	if (em_get_escape_state() == false){
		if (bt_chk_rel_btn(sectors[0], g_sfx_select) == true){
			ret_val = LV_SECTOR_0;
			clear_stage = true;
		} else if (bt_chk_rel_btn(sectors[1], g_sfx_select)){
			ret_val = LV_SECTOR_1;
			clear_stage = true;
		} else if (bt_chk_rel_btn(sectors[2], g_sfx_select)){
		} else if (bt_chk_rel_btn(sectors[3], g_sfx_select)){
		} else if (bt_chk_rel_btn(sectors[4], g_sfx_select)){
		} else if (sb_chck_rel_ret_btn() == true){
			ret_val = LV_SELECT_PLAYER_SCREEN;	
			clear_stage = true;
		}
	}
	if (clear_stage == true){
		destroy_sector_btns(sectors);
		level_initialized = false;
		sc_fx_destroy(&fx_state);
		sc_typewriter_free(&title);
		cached_revision = 0;
		attempted_revision = 0;
		cached_language = L10N_ENGLISH;
	}

	return ret_val;
}


