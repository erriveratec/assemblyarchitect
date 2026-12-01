#include "ui/screens/screen_common_sc.h"
#include "sdl_config.h"
#include "dimensions_dm.h"
#include "text_tx.h"
#include "aux.h"
#include "utf8_u8.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>


static const Uint32 TYPE_DELAY_MS = 90; 
static const int SELECTION_TITLE_H = 110;
static const int SELECTION_TITLE_Y = 155;
static const int SELECTION_SUBTITLE_HEIGHT = 55;
static const int SELECTION_DESCRIPTION_TEXT_HEIGHT = 40;

int sc_get_selection_subtitle_height(void)
{
    return SELECTION_SUBTITLE_HEIGHT;
}

int sc_get_selection_description_text_height(void)
{
    return SELECTION_DESCRIPTION_TEXT_HEIGHT;
}

bool sc_lookup_text(l10n_key_t key, const char **text)
{
	return sc_lookup_text_for_language(l10n_current_language(), key, text);
}

bool sc_lookup_text_for_language(l10n_language_t language, l10n_key_t key,
                                 const char **text)
{
	if (text == NULL) {
		SDL_Log("Cannot resolve screen localization without an output pointer");
		return false;
	}

	l10n_result_t result = l10n_lookup_key_for_language(language, key);
	if (result.status != L10N_OK || result.text == NULL ||
	    result.text[0] == '\0') {
		const char *name = l10n_key_name(key);
		SDL_Log("Could not resolve screen localization key '%s' (status %d)",
		        name != NULL ? name : "<invalid>", result.status);
		return false;
	}
	*text = result.text;
	return true;
}

SDL_Rect sc_get_selection_title_bounds(const char *text)
{
    SDL_Rect bounds;
    bounds.h = SELECTION_TITLE_H;
    bounds.w = get_text_width_fits_height(bounds.h, (char *)text);
    bounds.x = (dm_get_logical_width() - bounds.w) / 2;
    bounds.y = SELECTION_TITLE_Y;
    return bounds;
}

void sc_fx_init(sc_fx_t *fx, Uint64 cur_time)
{
	int W = dm_get_logical_width();
	int H = dm_get_logical_height();
    if (fx == NULL || fx->initialized) {
        return;
    }

    fx->electron = fx_electron_create(g_renderer, W, H, NULL);
    fx->anim_prev_ms = cur_time;
    fx->initialized = true;
}

void sc_fx_update_render(sc_fx_t *fx, Uint64 cur_time)
{
    if (fx == NULL || fx->initialized == false || fx->electron == NULL) {
        return;
    }

    float dt = (cur_time - fx->anim_prev_ms) / 1000.0f;
    fx->anim_prev_ms = cur_time;

    fx_electron_update(fx->electron, dt);
    fx_electron_render(fx->electron, g_renderer);
}

void sc_fx_destroy(sc_fx_t *fx)
{
    if (fx == NULL) {
        return;
    }

    if (fx->electron != NULL) {
        aa_electron_fx_destroy(fx->electron);
        fx->electron = NULL;
    }

    fx->anim_prev_ms = 0;
    fx->initialized = false;
}

void sc_typewriter_reset(sc_typewriter_t *tw)
{
    if (tw == NULL) {
        return;
    }

    tw->last_type_ms = 0;
    tw->type_index = 0;
    tw->character_count = 0;
    tw->done = false;
    tw->texture = NULL;
}

bool sc_typewriter_update(sc_typewriter_t *tw,
                          Uint64 cur_time,
                          SDL_Rect box,
                          const char *text,
                          SDL_Color color)
{
    if (tw == NULL || text == NULL) {
        return false;
    }

    if (tw->done) {
        return true;
    }

    if ((cur_time - tw->last_type_ms) >= TYPE_DELAY_MS) {
        tw->last_type_ms = cur_time;
        size_t previous_index = tw->type_index;
        bool complete = tx_draw_create_typewriter_text(&tw->texture,
                                                       box,
                                                       text,
                                                       &tw->type_index,
                                                       color);
        if (tw->type_index > previous_index) {
            tw->character_count++;
        }
        if (complete) {
            tw->done = true;
        }
    }
    return tw->done;
}

static bool sc_prefix_length(const char *text, size_t count,
                             size_t *prefix_length)
{
	if (text == NULL || prefix_length == NULL) {
		return false;
	}

	size_t length = strlen(text);
	size_t offset = 0;
	for (size_t index = 0; index < count && offset < length; index++) {
		size_t next = 0;
		if (!u8_next_boundary(text, length, offset, &next)) {
			return false;
		}
		offset = next;
	}
	*prefix_length = offset;
	return true;
}

bool sc_typewriter_refresh(sc_typewriter_t *tw, const char *text,
                           SDL_Color color)
{
	if (tw == NULL || text == NULL) {
		return false;
	}

	size_t full_length = strlen(text);
	if (full_length == 0 || !u8_is_valid(text, full_length)) {
		return false;
	}

	size_t visible_characters = tw->done ? SIZE_MAX : tw->character_count;
	size_t prefix_length = full_length;
	if (visible_characters != SIZE_MAX &&
	    !sc_prefix_length(text, visible_characters, &prefix_length)) {
		return false;
	}
	bool complete = tw->done || prefix_length == full_length;
	texture_t *replacement = NULL;
	if (prefix_length > 0) {
		char *prefix = malloc(prefix_length + 1);
		if (prefix == NULL) {
			return false;
		}
		memcpy(prefix, text, prefix_length);
		prefix[prefix_length] = '\0';
		replacement = dw_create_text_tex(prefix, color);
		free(prefix);
		if (replacement == NULL) {
			return false;
		}
	}

	dw_free_texture(tw->texture);
	tw->texture = replacement;
	tw->type_index = prefix_length;
	tw->character_count = complete ? 0 : visible_characters;
	if (complete) {
		size_t offset = 0;
		while (offset < full_length) {
			size_t next = 0;
			if (!u8_next_boundary(text, full_length, offset, &next)) {
				break;
			}
			offset = next;
			tw->character_count++;
		}
	}
	tw->done = complete;
	return true;
}

void sc_typewriter_free(sc_typewriter_t *tw)
{
    if (tw == NULL) {
        return;
    }

    if (tw->texture != NULL) {
        dw_free_texture(tw->texture);
        tw->texture = NULL;
    }

    tw->last_type_ms = 0;
    tw->type_index = 0;
    tw->character_count = 0;
    tw->done = false;
}


