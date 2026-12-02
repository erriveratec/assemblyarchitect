#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <SDL.h>
#include <SDL_mixer.h>
#include "dimensions_dm.h"
#include "levels_lv.h"
#include "aux.h"
#include "stage_buttons_sb.h"
#include "file_fl.h"
#include "stages.h"
#include "storage/save_sv.h"
#include "text_tx.h"
#include "level_config.h"
#include "ui/escape_menu_em.h"
#include "media/audio_au.h"
#include "localization_l10n.h"
#include "level_text_lt.h"
#include "ui/screens/screen_common_sc.h"

static const Uint32 SUBTITLE_FADE_MS       = 350;
static const Uint32 DESCRIPTION_FADE_MS    = 150;
static const Uint32 SEL_LEVEL_BUTTON_W     = 200;
static const Uint32 SEL_LEVEL_BUTTON_H     = 140;
static const Uint32 SEL_LEVEL_Y_OFS        = 70;
static const Uint32 SEL_LEVEL_COMPACT_Y_OFS = 30;
static const Uint32 SEL_LEVEL_COMPACT_MAX_H = 900;
static const Uint32 SEP_LEGTH              = 1200;
static const Uint32 BIG_SEPARATOR_H        = 6;
static const Uint32 SECTOR_TITLE_SEPARATOR = 24;
static const Uint32 LEVEL_HOVER_DESCRIPTION_BOTTOM_MARGIN = 16;
static const Uint32 SECTOR_BTN_SPACING     = 60;
static const Uint32 FIRST_BTN_OFS          = 3;

static SDL_Rect get_level_button_box(const char *screen_heading);
static int      get_sel_level_offset_y(void);
static SDL_Rect get_sector_subtitle_box(const char *screen_heading,
	                                    const char *msg);
static SDL_Rect get_subtitle_separator(const char *screen_heading);
static bool     create_sector_lvl_btns(iface_btn_t **btns, bool *levels,
                                       int sec_id,
	                                   const char *screen_heading);
static void     destroy_sector_lvl_btns(iface_btn_t **btns, int count);
static SDL_Rect get_sector_0_lower_separator(const char *screen_heading);
static bool     get_level_hover_description_bounds(SDL_Rect *out_bounds,
	                                               const char *screen_heading);
static int      get_fst_btn_ofs(void);
static int      get_level_btn_spacing(void);
static bool     build_level_screen_text(l10n_language_t language,
	                                    unsigned int sector_id,
	                                    char *screen_heading,
	                                    size_t heading_size,
	                                    char *sector_heading,
	                                    size_t sector_heading_size,
	                                    const char **sector_name);
static bool     refresh_level_screen_text(sc_typewriter_t *title,
	                                      texture_t **subtitle,
	                                      l10n_language_t language,
	                                      unsigned int sector_id,
	                                      char *screen_heading,
	                                      size_t heading_size,
	                                      char *sector_heading,
	                                      size_t sector_heading_size,
	                                      const char **sector_name);

typedef struct level_hover_cache_t {
	tx_styled_text_t **messages;
	int count;
} level_hover_cache_t;

typedef struct level_hover_state_t {
	tx_styled_text_t *texture;
	Uint64           changed_at_ms;
	int              previous_button_index;
} level_hover_state_t;

static void draw_sector_hover_description(iface_btn_t **buttons,
                                          const level_hover_cache_t *cache,
                                          level_hover_state_t *state,
                                          Uint64 current_time,
                                          const char *screen_heading);

static void destroy_level_hover_cache(level_hover_cache_t *cache)
{
	if (cache == NULL) return;
	for (int index = 0; index < cache->count; index++) {
		tx_free_styled_text(cache->messages[index]);
		cache->messages[index] = NULL;
	}
	free(cache->messages);
	*cache = (level_hover_cache_t){0};
}

static bool build_level_hover_cache(int first_level_id,
	                               l10n_language_t language,
	                               const char *screen_heading,
	                               level_hover_cache_t *cache)
{
	if (cache == NULL) return false;
	*cache = (level_hover_cache_t){0};
	SDL_Rect bounds;
	if (!get_level_hover_description_bounds(&bounds, screen_heading)) {
		return false;
	}
	cache->messages = calloc(LV_SECTOR_LV_QTY, sizeof(*cache->messages));
	if (cache->messages == NULL) return false;
	cache->count = LV_SECTOR_LV_QTY;
	int text_height = sc_get_selection_description_text_height();
	if (text_height <= 0) return false;
	int max_rows = bounds.h / text_height;
	const tx_styled_text_options_t description_options = {
		.highlight_arch_tokens = false,
		.parse_authoring_prefixes = false,
		.body_color = C_GREY
	};
	for (int index = 0; index < LV_SECTOR_LV_QTY; index++) {
		int level_id = first_level_id + index;
		lt_level_text_t text = {0};
		if (!lt_get(level_id, language, &text)) {
			SDL_Log("Missing localized hover description for level %d", level_id);
			destroy_level_hover_cache(cache);
			return false;
		}
		cache->messages[index] = tx_create_styled_text_for_width(
			bounds.w, text_height, text.hover_message, &description_options);
		if (cache->messages[index] == NULL ||
		    cache->messages[index]->row_count <= 0 ||
		    cache->messages[index]->row_count > max_rows) {
			SDL_Log("Localized hover description does not fit level %d bounds",
			        level_id);
			destroy_level_hover_cache(cache);
			return false;
		}
		for (int row = 0; row < cache->messages[index]->row_count; row++) {
			if (cache->messages[index]->rows[row].rendered_width > bounds.w) {
				SDL_Log("Localized hover description exceeds level %d width",
				        level_id);
				destroy_level_hover_cache(cache);
				return false;
			}
		}
	}
	return true;
}

static void reset_level_hover_state(level_hover_state_t *state)
{
	state->texture               = NULL;
	state->changed_at_ms         = 0;
	state->previous_button_index = -1;
}

static void draw_sector_hover_description(iface_btn_t **buttons,
                                          const level_hover_cache_t *cache,
                                          level_hover_state_t *state,
                                          Uint64 current_time,
                                          const char *screen_heading)
{
	int current_button_index = -1;
	for (int index = 0; index < LV_SECTOR_LV_QTY; index++) {
		int hover_state =
		    bt_draw_iface_btn(buttons[index], em_get_escape_state(), NULL);
		if (hover_state == BTN_HOVER || hover_state == BTN_CLICKPRESS)
			current_button_index = index;
	}

	if (current_button_index != state->previous_button_index) {
		state->previous_button_index = current_button_index;
		state->changed_at_ms         = current_time;
		state->texture = current_button_index >= 0
		                     ? cache->messages[current_button_index]
		                     : NULL;
	}

	tx_styled_text_t *texture = state->texture;
	if (texture == NULL || texture->row_count <= 0)
		return;

	Uint64 elapsed = current_time - state->changed_at_ms;
	float  fade    = (float)elapsed / (float)DESCRIPTION_FADE_MS;
	if (fade < 0.0f)
		fade = 0.0f;
	if (fade > 1.0f)
		fade = 1.0f;
	Uint8 alpha = (Uint8)(fade * 255.0f);
	tx_set_styled_text_alpha(texture, alpha);

	SDL_Rect bounds;
	if (!get_level_hover_description_bounds(&bounds, screen_heading))
		return;
	int text_height = sc_get_selection_description_text_height();
	tx_draw_styled_text(bounds, text_height,
	                     texture, 0);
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
static int get_fst_btn_ofs(void) { return FIRST_BTN_OFS; }

/* Function: get_level_btn_spacing
 * -----------------------------------------------------------------------------
 * Returns the spacing define for each of the buttons of the sector selection
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	int with the ammount of spacing
 */
static int get_level_btn_spacing(void)
{
	return SECTOR_BTN_SPACING;
}

/* Function: get_subtitle_upper_separator
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the upper separator o select sector
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_subtitle_separator(const char *screen_heading)
{
	int logical_width = dm_get_logical_width();

	SDL_Rect r = get_sector_subtitle_box(screen_heading, screen_heading);
	SDL_Rect b;
	b.w = SEP_LEGTH;
	b.h = BIG_SEPARATOR_H;
	b.x = (logical_width - b.w) / 2;
	b.y = r.y + r.h + (int)SECTOR_TITLE_SEPARATOR;
	return b;
}

/* Function: get_sector_subtitle_box
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the upper separator o select sector
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_sector_subtitle_box(const char *screen_heading,
	                                    const char *msg)
{

	SDL_Rect r = sc_get_selection_title_bounds(screen_heading);
	SDL_Rect b;
	b.h = sc_get_selection_subtitle_height();
	b.w = get_text_width_fits_height(b.h, (char *)msg);
	b.x = dm_get_logical_width() / 2 - b.w / 2;
	b.y = r.y + r.h;
	return b;
}

/* Function: get_sector_0_lower_separator
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the sector separator
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the objecto
 */
static SDL_Rect get_sector_0_lower_separator(const char *screen_heading)
{
	int logical_width = dm_get_logical_width();

	SDL_Rect r        = get_level_button_box(screen_heading);
	int      y_offset = get_sel_level_offset_y();
	SDL_Rect b;
	b.w = SEP_LEGTH;
	b.h = BIG_SEPARATOR_H;
	b.x = (logical_width - b.w) / 2;
	b.y = r.y + 2 * y_offset;

	return b;
}

/* Keep wrapped hover text below the separator and wholly inside the viewport. */
static bool get_level_hover_description_bounds(SDL_Rect *out_bounds,
	                                           const char *screen_heading)
{
	if (out_bounds == NULL)
		return false;

	int logical_width = dm_get_logical_width();
	int logical_height = dm_get_logical_height();
	int text_height = sc_get_selection_description_text_height();
	int separator_gap = (int)SECTOR_TITLE_SEPARATOR;
	int bottom_margin =
		(int)LEVEL_HOVER_DESCRIPTION_BOTTOM_MARGIN;
	if (logical_width <= 0 || logical_height <= 0 || text_height <= 0 ||
	    separator_gap < 0 || bottom_margin < 0)
		return false;

	SDL_Rect separator = get_sector_0_lower_separator(screen_heading);
	if (separator.w <= 0 || separator.h <= 0)
		return false;

	int64_t separator_left = separator.x;
	int64_t separator_right = separator_left + separator.w;
	int64_t left = separator_left > 0 ? separator_left : 0;
	int64_t right = separator_right < logical_width
			 ? separator_right : logical_width;
	int64_t top = (int64_t)separator.y + separator.h + separator_gap;
	int64_t bottom = (int64_t)logical_height - bottom_margin;
	int64_t width = right - left;
	int64_t height = bottom - top;
	if (width <= 0 || height < text_height || left < 0 || top < 0 ||
	    right > logical_width || bottom > logical_height || left > INT_MAX ||
	    top > INT_MAX || width > INT_MAX || height > INT_MAX)
		return false;

	*out_bounds = (SDL_Rect){
		.x = (int)left,
		.y = (int)top,
		.w = (int)width,
		.h = (int)height
	};
	return true;
}

/* Function: get_sel_level_offset_y
 * -----------------------------------------------------------------------------
 * Returns the offset for the sel level buttons
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	int with the offset for the sel level buttons
 */
static int get_sel_level_offset_y(void)
{
	Uint32 row_gap = dm_get_logical_height() <=
				     (int)SEL_LEVEL_COMPACT_MAX_H
	                     ? SEL_LEVEL_COMPACT_Y_OFS : SEL_LEVEL_Y_OFS;
	int y_offset = (int)(SEL_LEVEL_BUTTON_H + row_gap);
	return y_offset;
}

/* Function: get_level_button_box
 * -----------------------------------------------------------------------------
 * Returns the box dimensions for the object.
 *
 * Arguments:
 *	Void.
 *
 * Return:
 *	SDL_Rect with the positions of the object
 */
static SDL_Rect get_level_button_box(const char *screen_heading)
{
	int logical_width = dm_get_logical_width();

	SDL_Rect r = get_subtitle_separator(screen_heading);
	SDL_Rect b;
	b.w = SEL_LEVEL_BUTTON_W;
	b.h = SEL_LEVEL_BUTTON_H;
	b.x = (logical_width - (4 * b.w + 3 * b.w / 2)) / 2;
	b.y = r.y + r.h + get_level_btn_spacing() + get_fst_btn_ofs();

	return b;
}

/* Function: create_level_btns
 * -----------------------------------------------------------------------------
 * Creates the corresponding sector buttons
 *
 * Arguments:
 * 	Pointer of pointer of the buttons
 *	Pointer with an array of available levels
 *	The quantity of levels that will be initialized
 *
 * Return:
 *	Void.
 */
static bool create_sector_lvl_btns(iface_btn_t **btns, bool *lvls, int sec_id,
	                               const char *screen_heading)
{
	assert(btns != NULL && "The buttons pointer is NULL");
	assert(lvls != NULL && "The levels pointer is NULL");

	SDL_Rect r        = get_level_button_box(screen_heading);
	SDL_Rect b        = r;
	int      y_offset = get_sel_level_offset_y();

	int start;
	int finish;

	if (sec_id == LV_SECTOR_0) {
		start  = 0;
		finish = LV_SECTOR_1_START;
	} else if (sec_id == LV_SECTOR_1) {
		start  = LV_SECTOR_1_START;
		finish = LV_SECTOR_2_START;
	} else if (sec_id == LV_SECTOR_2) {
		start  = LV_SECTOR_2_START;
		finish = LV_SECTOR_3_START;
	} else if (sec_id == LV_SECTOR_3) {
		start  = LV_SECTOR_3_START;
		finish = LV_SECTOR_4_START;
	} else if (sec_id == LV_SECTOR_4) {
		start  = LV_SECTOR_4_START;
		finish = LV_LEVEL_QUANTITY;
	} else {
		return false;
	}
	int counter = 0;
	for (int i = start; i < finish; i++) {
		char      *btn_text    = ax_number_to_hex_string_two_digits(i);
		texture_t *btn_texture = dw_create_text_tex(
			btn_text, lvls[i] ? C_WHITE : C_GREY);
		free(btn_text);
		if (btn_texture == NULL) {
			destroy_sector_lvl_btns(btns, counter);
			return false;
		}
		btns[counter] = bt_create_iface_btn(b, btn_texture, lvls[i]);
		if (btns[counter] == NULL) {
			dw_free_texture(btn_texture);
			destroy_sector_lvl_btns(btns, counter);
			return false;
		}
		b.x += r.w + r.w / 2;
		if ((i % 4) == 3) {
			b.x = r.x;
			b.y += y_offset;
		}
		counter++;
	}
	return true;
}

static void destroy_sector_lvl_btns(iface_btn_t **btns, int count)
{
	if (btns == NULL) {
		return;
	}
	for (int index = 0; index < count; index++) {
		if (btns[index] != NULL) {
			bt_destroy_iface_btn(btns[index]);
			btns[index] = NULL;
		}
	}
}

static bool build_level_screen_text(l10n_language_t language,
	                                unsigned int sector_id,
	                                char *screen_heading,
	                                size_t heading_size,
	                                char *sector_heading,
	                                size_t sector_heading_size,
	                                const char **sector_name)
{
	const char *level_heading = NULL;
	const char *sector_label = NULL;
	l10n_key_t name_key = l10n_sector_name_key(sector_id);
	if (name_key == L10N_KEY_COUNT ||
	    !sc_lookup_text_for_language(language, L10N_KEY_SCREEN_LEVEL_HEADING,
	                                 &level_heading) ||
	    !sc_lookup_text_for_language(language, L10N_KEY_SCREEN_SECTOR_LABEL,
	                                 &sector_label) ||
	    !sc_lookup_text_for_language(language, name_key, sector_name)) {
		return false;
	}

	int heading_length = snprintf(screen_heading, heading_size, "%s",
	                              level_heading);
	int sector_length = snprintf(sector_heading, sector_heading_size,
	                             "%s [%02u]", sector_label, sector_id);
	if (heading_length < 0 || (size_t)heading_length >= heading_size ||
	    sector_length < 0 ||
	    (size_t)sector_length >= sector_heading_size) {
		SDL_Log("Localized level-selection heading exceeds its display buffer");
		return false;
	}
	return true;
}

static bool refresh_level_screen_text(sc_typewriter_t *title,
	                                  texture_t **subtitle,
	                                  l10n_language_t language,
	                                  unsigned int sector_id,
	                                  char *screen_heading,
	                                  size_t heading_size,
	                                  char *sector_heading,
	                                  size_t sector_heading_size,
	                                  const char **sector_name)
{
	if (!build_level_screen_text(language, sector_id, screen_heading,
	                            heading_size, sector_heading,
	                            sector_heading_size, sector_name)) {
		return false;
	}
	texture_t *replacement = dw_create_text_tex(*sector_name, C_SILVERGREY);
	if (replacement == NULL) {
		SDL_Log("Could not create localized level-selection sector subtitle");
		return false;
	}
	SDL_SetTextureAlphaMod(replacement->texture, 0);
	if (!sc_typewriter_refresh(title, sector_heading, C_SILVERGREY)) {
		dw_free_texture(replacement);
		SDL_Log("Could not refresh level-selection heading");
		return false;
	}

	texture_t *previous = *subtitle;
	*subtitle = replacement;
	dw_free_texture(previous);
	return true;
}

static void replace_level_hover_cache(level_hover_cache_t *cache,
	                                  level_hover_cache_t *replacement,
	                                  level_hover_state_t *state)
{
	level_hover_cache_t previous = *cache;
	*cache = *replacement;
	*replacement = (level_hover_cache_t){0};
	state->texture = state->previous_button_index >= 0 &&
	                 state->previous_button_index < LV_SECTOR_LV_QTY
	                     ? cache->messages[state->previous_button_index]
	                     : NULL;
	destroy_level_hover_cache(&previous);
}

static void destroy_level_selection_assets(iface_btn_t ***levels,
	                                      int level_count,
	                                      texture_t **subtitle,
	                                      sc_fx_t *fx_state,
	                                      sc_typewriter_t *title,
	                                      level_hover_state_t *hover_state,
	                                      level_hover_cache_t *hover_cache)
{
	if (levels != NULL && *levels != NULL) {
		destroy_sector_lvl_btns(*levels, level_count);
		free(*levels);
		*levels = NULL;
	}
	if (subtitle != NULL) {
		dw_free_texture(*subtitle);
		*subtitle = NULL;
	}
	sc_fx_destroy(fx_state);
	sc_typewriter_free(title);
	reset_level_hover_state(hover_state);
	destroy_level_hover_cache(hover_cache);
}

/* Function: sl_select_level_sector_1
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
int sl_select_level_sector_1(void)
{
	static bool          level_initialized = false;
	static bool          player_levels[LV_LEVEL_QUANTITY];
	static iface_btn_t **levels  = NULL;
	static uint64_t      cached_revision;
	static uint64_t      attempted_revision;
	static l10n_language_t cached_language = L10N_ENGLISH;
	int                  ret_val = LV_SECTOR_1;

	static sc_fx_t         fx_state = {0};
	static sc_typewriter_t title    = {0};

	static Uint64 sub_start_ms;
	static bool sub_fade_started;
	static level_hover_state_t hover_state = {.previous_button_index = -1};
	static level_hover_cache_t hover_cache = {0};
	level_hover_cache_t replacement_hover = {0};
	Uint64        cur_time     = SDL_GetTicks64();
	uint64_t      revision     = l10n_revision();
	bool          change_stage = false;

	static texture_t *subtitle  = NULL;
	Uint8             sub_alpha = 0;
	char screen_heading[128];
	char sector_heading[128];
	const char *sub_text = NULL;

	if (level_initialized == false) {
		if (revision == 0 || attempted_revision == revision) {
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_SECTOR;
			}
			return ret_val;
		}
		attempted_revision = revision;
		sv_load_architect(g_player, player_levels);
		levels = calloc(LV_SECTOR_LV_QTY, sizeof(*levels));
		bool built = levels != NULL &&
			build_level_screen_text(l10n_current_language(), 1,
			                        screen_heading, sizeof(screen_heading),
			                        sector_heading, sizeof(sector_heading),
			                        &sub_text);
		if (built) {
			built = create_sector_lvl_btns(levels, player_levels,
			                               LV_SECTOR_1, screen_heading);
		}
		if (built) {
			subtitle = dw_create_text_tex(sub_text, C_SILVERGREY);
			built = subtitle != NULL;
		}
		if (built) {
			built = build_level_hover_cache(
				LV_SECTOR_1_START, l10n_current_language(), screen_heading,
				&replacement_hover);
		}
		if (!built) {
			destroy_level_hover_cache(&replacement_hover);
			destroy_level_selection_assets(&levels, LV_SECTOR_LV_QTY,
			                               &subtitle, &fx_state, &title,
			                               &hover_state, &hover_cache);
			SDL_Log("Could not initialize level-selection assets for localization revision %llu",
			        (unsigned long long)revision);
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_SECTOR;
			}
			return ret_val;
		}
		reset_level_hover_state(&hover_state);
		replace_level_hover_cache(&hover_cache, &replacement_hover,
		                          &hover_state);
		level_initialized = true;
		cached_revision = revision;
		cached_language = l10n_current_language();
		sub_fade_started = false;
		sub_start_ms = 0;
		sc_typewriter_reset(&title);
		sc_fx_init(&fx_state, cur_time);
		SDL_SetTextureAlphaMod(subtitle->texture, sub_alpha);
	} else if (cached_revision != revision &&
	           attempted_revision != revision) {
		attempted_revision = revision;
		char refreshed_heading[128];
		char refreshed_sector_heading[128];
		const char *refreshed_sector_name = NULL;
		bool refreshed = revision != 0 &&
			build_level_screen_text(
				l10n_current_language(), 1, refreshed_heading,
				sizeof(refreshed_heading), refreshed_sector_heading,
				sizeof(refreshed_sector_heading), &refreshed_sector_name) &&
			build_level_hover_cache(
				LV_SECTOR_1_START, l10n_current_language(),
				refreshed_heading, &replacement_hover) &&
			refresh_level_screen_text(
				&title, &subtitle, l10n_current_language(), 1,
				screen_heading, sizeof(screen_heading), sector_heading,
				sizeof(sector_heading), &sub_text);
		if (refreshed) {
			replace_level_hover_cache(&hover_cache, &replacement_hover,
			                          &hover_state);
			cached_revision = revision;
			cached_language = l10n_current_language();
		} else {
			destroy_level_hover_cache(&replacement_hover);
			SDL_Log("Could not refresh level-selection assets for localization revision %llu",
			        (unsigned long long)revision);
		}
	}

	if (!level_initialized ||
	    !build_level_screen_text(cached_language, 1, screen_heading,
	                             sizeof(screen_heading), sector_heading,
	                             sizeof(sector_heading), &sub_text)) {
		return ret_val;
	}

	sc_fx_update_render(&fx_state, cur_time);
	SDL_Rect b = sc_get_selection_title_bounds(sector_heading);
	bool     title_done =
	    sc_typewriter_update(&title, cur_time, b, sector_heading, C_SILVERGREY);
	if (title.texture != NULL) {
		dw_draw_texture_fit_h(b, title.texture);
	}

	if (title_done == true) {
		if (sub_fade_started == false) {
			sub_start_ms     = cur_time;
			sub_fade_started = true;
		}
		Uint64 elapsed = cur_time - sub_start_ms;
		if (elapsed < SUBTITLE_FADE_MS) {
			float t = (float)elapsed / (float)SUBTITLE_FADE_MS;
			if (t < 0.0f)
				t = 0.0f;
			if (t > 1.0f)
				t = 1.0f;
			sub_alpha = (Uint8)(t * 255.0f);
		} else {
			sub_alpha = 255;
		}
		SDL_SetTextureAlphaMod(subtitle->texture, sub_alpha);
	}

	SDL_Rect sub_box = get_sector_subtitle_box(screen_heading, sub_text);
	dw_draw_texture_fit_h(sub_box, subtitle);

	dw_draw_filled_rectangle(get_subtitle_separator(screen_heading), C_SHADOWGREY,
	                         C_SHADOWGREY);
	sb_draw_ret_btn();

	draw_sector_hover_description(levels, &hover_cache, &hover_state,
	                              cur_time, screen_heading);

	if (bt_chk_rel_iface_btn(levels[0], g_sfx_select)) {
		ret_val      = LV_LEVEL_8;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[1], g_sfx_select)) {
		ret_val      = LV_LEVEL_9;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[2], g_sfx_select)) {
		ret_val      = LV_LEVEL_10;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[3], g_sfx_select)) {
		ret_val      = LV_LEVEL_11;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[4], g_sfx_select)) {
		ret_val      = LV_LEVEL_12;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[5], g_sfx_select)) {
		ret_val      = LV_LEVEL_13;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[6], g_sfx_select)) {
		ret_val      = LV_LEVEL_14;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[7], g_sfx_select)) {
		ret_val      = LV_LEVEL_15;
		change_stage = true;
	} else if (sb_chck_rel_ret_btn() == true) {
		ret_val      = LV_SELECT_SECTOR;
		change_stage = true;
	}
	if (change_stage == true) {
		destroy_level_selection_assets(&levels, LV_SECTOR_LV_QTY,
		                               &subtitle, &fx_state, &title,
		                               &hover_state, &hover_cache);
		level_initialized = false;
		cached_revision = 0;
		attempted_revision = 0;
		cached_language = L10N_ENGLISH;
		sub_fade_started = false;
		sub_start_ms = 0;
	}

	return ret_val;
}

/* Function: sl_select_level_sector_0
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
int sl_select_level_sector_0(void)
{
	static bool          level_initialized = false;
	static bool          player_levels[LV_LEVEL_QUANTITY];
	static iface_btn_t **levels  = NULL;
	static uint64_t      cached_revision;
	static uint64_t      attempted_revision;
	static l10n_language_t cached_language = L10N_ENGLISH;
	int                  ret_val = LV_SECTOR_0;

	static sc_fx_t         fx_state = {0};
	static sc_typewriter_t title    = {0};

	static Uint64 sub_start_ms;
	static bool sub_fade_started;
	static level_hover_state_t hover_state = {.previous_button_index = -1};
	static level_hover_cache_t hover_cache = {0};
	level_hover_cache_t replacement_hover = {0};
	Uint64        cur_time     = SDL_GetTicks64();
	uint64_t      revision     = l10n_revision();
	bool          change_stage = false;

	static texture_t *subtitle  = NULL;
	Uint8             sub_alpha = 0;
	char screen_heading[128];
	char sector_heading[128];
	const char *sub_text = NULL;

	if (level_initialized == false) {
		if (revision == 0 || attempted_revision == revision) {
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_SECTOR;
			}
			return ret_val;
		}
		attempted_revision = revision;
		sv_load_architect(g_player, player_levels);
		levels = calloc(LV_SECTOR_LV_QTY, sizeof(*levels));
		bool built = levels != NULL &&
			build_level_screen_text(l10n_current_language(), 0,
			                        screen_heading, sizeof(screen_heading),
			                        sector_heading, sizeof(sector_heading),
			                        &sub_text);
		if (built) {
			built = create_sector_lvl_btns(levels, player_levels,
			                               LV_SECTOR_0, screen_heading);
		}
		if (built) {
			subtitle = dw_create_text_tex(sub_text, C_SILVERGREY);
			built = subtitle != NULL;
		}
		if (built) {
			built = build_level_hover_cache(
				0, l10n_current_language(), screen_heading,
				&replacement_hover);
		}
		if (!built) {
			destroy_level_hover_cache(&replacement_hover);
			destroy_level_selection_assets(&levels, LV_SECTOR_LV_QTY,
			                               &subtitle, &fx_state, &title,
			                               &hover_state, &hover_cache);
			SDL_Log("Could not initialize level-selection assets for localization revision %llu",
			        (unsigned long long)revision);
			sb_draw_ret_btn();
			if (sb_chck_rel_ret_btn()) {
				attempted_revision = 0;
				return LV_SELECT_SECTOR;
			}
			return ret_val;
		}
		reset_level_hover_state(&hover_state);
		replace_level_hover_cache(&hover_cache, &replacement_hover,
		                          &hover_state);
		level_initialized = true;
		cached_revision = revision;
		cached_language = l10n_current_language();
		sub_fade_started = false;
		sub_start_ms = 0;
		sc_typewriter_reset(&title);
		sc_fx_init(&fx_state, cur_time);
		SDL_SetTextureAlphaMod(subtitle->texture, sub_alpha);
	} else if (cached_revision != revision &&
	           attempted_revision != revision) {
		attempted_revision = revision;
		char refreshed_heading[128];
		char refreshed_sector_heading[128];
		const char *refreshed_sector_name = NULL;
		bool refreshed = revision != 0 &&
			build_level_screen_text(
				l10n_current_language(), 0, refreshed_heading,
				sizeof(refreshed_heading), refreshed_sector_heading,
				sizeof(refreshed_sector_heading), &refreshed_sector_name) &&
			build_level_hover_cache(
				0, l10n_current_language(), refreshed_heading,
				&replacement_hover) &&
			refresh_level_screen_text(
				&title, &subtitle, l10n_current_language(), 0,
				screen_heading, sizeof(screen_heading), sector_heading,
				sizeof(sector_heading), &sub_text);
		if (refreshed) {
			replace_level_hover_cache(&hover_cache, &replacement_hover,
			                          &hover_state);
			cached_revision = revision;
			cached_language = l10n_current_language();
		} else {
			destroy_level_hover_cache(&replacement_hover);
			SDL_Log("Could not refresh level-selection assets for localization revision %llu",
			        (unsigned long long)revision);
		}
	}

	if (!level_initialized ||
	    !build_level_screen_text(cached_language, 0, screen_heading,
	                             sizeof(screen_heading), sector_heading,
	                             sizeof(sector_heading), &sub_text)) {
		return ret_val;
	}

	sc_fx_update_render(&fx_state, cur_time);
	SDL_Rect b = sc_get_selection_title_bounds(sector_heading);
	bool     title_done =
	    sc_typewriter_update(&title, cur_time, b, sector_heading, C_SILVERGREY);
	if (title.texture != NULL) {
		dw_draw_texture_fit_h(b, title.texture);
	}

	if (title_done == true) {
		if (sub_fade_started == false) {
			sub_start_ms     = cur_time;
			sub_fade_started = true;
		}
		Uint64 elapsed = cur_time - sub_start_ms;
		if (elapsed < SUBTITLE_FADE_MS) {
			float t = (float)elapsed / (float)SUBTITLE_FADE_MS;
			if (t < 0.0f)
				t = 0.0f;
			if (t > 1.0f)
				t = 1.0f;
			sub_alpha = (Uint8)(t * 255.0f);
		} else {
			sub_alpha = 255;
		}
		SDL_SetTextureAlphaMod(subtitle->texture, sub_alpha);
	}

	SDL_Rect sub_box = get_sector_subtitle_box(screen_heading, sub_text);
	dw_draw_texture_fit_h(sub_box, subtitle);

	dw_draw_filled_rectangle(get_subtitle_separator(screen_heading), C_SHADOWGREY,
	                         C_SHADOWGREY);
	sb_draw_ret_btn();

	draw_sector_hover_description(levels, &hover_cache, &hover_state,
	                              cur_time, screen_heading);

	if (bt_chk_rel_iface_btn(levels[0], g_sfx_select)) {
		ret_val      = LV_LEVEL_0;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[1], g_sfx_select)) {
		ret_val      = LV_LEVEL_1;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[2], g_sfx_select)) {
		ret_val      = LV_LEVEL_2;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[3], g_sfx_select)) {
		ret_val      = LV_LEVEL_3;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[4], g_sfx_select)) {
		ret_val      = LV_LEVEL_4;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[5], g_sfx_select)) {
		ret_val      = LV_LEVEL_5;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[6], g_sfx_select)) {
		ret_val      = LV_LEVEL_6;
		change_stage = true;
	} else if (bt_chk_rel_iface_btn(levels[7], g_sfx_select)) {
		ret_val      = LV_LEVEL_7;
		change_stage = true;
	} else if (sb_chck_rel_ret_btn() == true) {
		ret_val      = LV_SELECT_SECTOR;
		change_stage = true;
	}
	if (change_stage == true) {
		destroy_level_selection_assets(&levels, LV_SECTOR_LV_QTY,
		                               &subtitle, &fx_state, &title,
		                               &hover_state, &hover_cache);
		level_initialized = false;
		cached_revision = 0;
		attempted_revision = 0;
		cached_language = L10N_ENGLISH;
		sub_fade_started = false;
		sub_start_ms = 0;
	}

	return ret_val;
}
