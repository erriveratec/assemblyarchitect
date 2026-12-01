#ifndef SCREEN_COMMON_SC_H
#define SCREEN_COMMON_SC_H

#include <stdbool.h>
#include <SDL.h>
#include "electron_fx.h"
#include "draw_dw.h"
#include "localization_l10n.h"

SDL_Rect sc_get_selection_title_bounds(const char *text);
int sc_get_selection_subtitle_height(void);
int sc_get_selection_description_text_height(void);
bool sc_lookup_text(l10n_key_t key, const char **text);
bool sc_lookup_text_for_language(l10n_language_t language, l10n_key_t key,
                                 const char **text);


typedef struct sc_fx_t {
    fx_electron_t *electron;
    Uint64 anim_prev_ms;
    bool initialized;
} sc_fx_t;

void sc_fx_init(sc_fx_t *fx, Uint64 cur_time);
void sc_fx_update_render(sc_fx_t *fx, Uint64 cur_time);
void sc_fx_destroy(sc_fx_t *fx);

typedef struct sc_typewriter_t {
    Uint64 last_type_ms;
    size_t type_index;
    size_t character_count;
    bool done;
    texture_t *texture;
} sc_typewriter_t;

void sc_typewriter_reset(sc_typewriter_t *tw);

bool sc_typewriter_update(sc_typewriter_t *tw,
                          Uint64 cur_time,
                          SDL_Rect box,
                          const char *text,
                          SDL_Color color);

/* Stages the currently visible code-point prefix of replacement text and
 * commits it without resetting typewriter timing or completion state. */
bool sc_typewriter_refresh(sc_typewriter_t *tw, const char *text,
                           SDL_Color color);

void sc_typewriter_free(sc_typewriter_t *tw);

#endif

