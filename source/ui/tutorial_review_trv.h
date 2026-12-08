#ifndef TUTORIAL_REVIEW_TRV_H
#define TUTORIAL_REVIEW_TRV_H

#include <stdbool.h>

#ifdef TRV_TESTING
#include "draw_dw.h"
#include "text_tx.h"
#endif

typedef struct trv_controller_t trv_controller_t;

/* The caller owns the controller and must clear it before replacing tutorial
 * content. It retains presentation assets, never tutorial-step pointers. */
trv_controller_t *trv_create(void);
void trv_destroy(trv_controller_t **controller);
void trv_clear(trv_controller_t *controller);
bool trv_open(trv_controller_t *controller);
bool trv_update(trv_controller_t *controller);
bool trv_handle_escape(trv_controller_t *controller);
bool trv_is_active(const trv_controller_t *controller);
bool trv_owns_frame(const trv_controller_t *controller);
void trv_draw(const trv_controller_t *controller);
/* Call after the complete stage frame, including rendering, has finished. */
void trv_finish_frame(trv_controller_t *controller);

#ifdef TRV_TESTING
bool trv_get_state_for_testing(
	const trv_controller_t *controller, int *page_index, int *total_pages,
	SDL_Rect *frame, SDL_Rect *body, SDL_Rect *previous, SDL_Rect *next,
	SDL_Rect *close, const tx_styled_text_t **current_body);
#endif

#endif
