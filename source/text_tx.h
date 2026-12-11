#ifndef TEXT_TX_H
#define TEXT_TX_H
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "draw_dw.h"
#include "localization_l10n.h"


enum text_box_positions {
	TX_BOX_MIN,
	TX_INS_BOX,
	TX_UPPER_BOX,
	TX_UPPER_RIGHT_BOX,
	TX_CENTER_BOX,
	TX_CENTER_RIGHT_BOX,
	TX_LOWER_BOX,
	TX_CODE_BOX,
	TX_STAGEBUTTON_BOX,
	TX_CENTER_UP_BOX,
	TX_ERROR_BOX,
	TX_BOX_MAX
};

/* Semantic regions inside the chrome-aware content rectangle. The zero value
 * keeps the shared content rectangle for body text and the historical
 * bottom-message placement used by non-tutorial dialogs. */
typedef enum tx_text_box_regions_t {
	TX_TEXT_REGIONS_CONTENT = 0,
	/* Padded tutorial body without a dismissal footer. */
	TX_TEXT_REGIONS_TUTORIAL_BODY,
	/* Padded tutorial body above a dedicated dismissal-hint footer. */
	TX_TEXT_REGIONS_TUTORIAL_BODY_FOOTER
} tx_text_box_regions_t;

typedef struct tx_text_box_options_t {
	enum text_box_positions position;
	bool large_box;
	bool large_text;
	tx_text_box_regions_t regions;
} tx_text_box_options_t;

typedef struct tx_text_layout_info_t {
	int required_rows;
	int visible_rows;
	int overflow_rows;
	bool overflowed;
} tx_text_layout_info_t;

typedef struct tx_styled_text_options_t {
	/* Recolor only complete recognized architecture tokens green. Opt-in. */
	bool highlight_arch_tokens;
	/* Parse and strip tutorial @syntax, @directive, and @warning prefixes. */
	bool parse_authoring_prefixes;
	/* Remove complete @directive lines before wrapping. Opt-in. */
	bool exclude_directive_lines;
	/* Color for ordinary text; syntax-prefix colors remain role-specific. */
	SDL_Color body_color;
} tx_styled_text_options_t;

typedef enum tx_text_style_t {
	TX_TEXT_STYLE_BODY,
	TX_TEXT_STYLE_SYNTAX,
	TX_TEXT_STYLE_DIRECTIVE,
	TX_TEXT_STYLE_WARNING
} tx_text_style_t;

typedef struct tx_text_fragment_t {
	texture_t *texture;
	int x_offset;
} tx_text_fragment_t;

typedef struct tx_styled_row_t {
	tx_text_fragment_t *fragments;
	int fragment_count;
	int rendered_width;
#ifdef TX_STYLED_TEXT_TESTING
	/* Whitespace is measured but has no texture fragment; retain row source only
	 * in test builds so wrapping can be verified without pixel/OCR inspection. */
	char *test_text;
#endif
} tx_styled_row_t;

/* Owns its rows and every fragment texture stored in them. */
typedef struct tx_styled_text_t {
	tx_styled_row_t *rows;
	int row_count;
} tx_styled_text_t;

/* Output pointers may be NULL, but at least one output must be requested. */
bool tx_get_text_box_rects(const tx_text_box_options_t *options,
						   SDL_Rect *box, SDL_Rect *content,
						   int *text_height);

#ifdef TX_STYLED_TEXT_TESTING
/* Resolves the body and, when requested by options->regions, footer regions
 * used by styled box messages and dismissal hints. footer may be NULL. */
bool tx_get_text_box_regions_for_testing(
	const tx_text_box_options_t *options, SDL_Rect *body, SDL_Rect *footer);
#endif

/* Initializes shared messages and localized headers for the active language. */
void tx_init_global_msgs(void);
/* Stages and commits the localized dismissal hint and all shared headers as one
 * set for the active revision. A true retry flag permits one explicit retry of
 * a previously failed revision. */
bool tx_refresh_global_msgs(bool retry_failed_revision);
/* Frees shared dismissal-message and header textures; safe to call repeatedly. */
void tx_destroy_global_msgs(void);
/* Creates an owned tutorial dismissal hint (message.click_to_continue) only
 * when the requested translation exists. */
texture_array_t *tx_create_tutorial_dismiss_hint_for_language(
	l10n_language_t language);
/* Creates an owned localized header. Missing translations use the standard
 * English fallback. TX_NONE, invalid IDs, unavailable translations, and
 * texture failures return NULL. */
texture_t *tx_create_header_texture_for_language(
	int header, l10n_language_t language);
#ifdef TX_GLOBAL_MSG_TESTING
typedef texture_t *(*tx_header_texture_factory_t)(
	const char *text, SDL_Color color);
void tx_set_header_texture_factory_for_testing(
	tx_header_texture_factory_t factory);
#endif
/* Draws a borrowed dismissal hint without refreshing the shared messages. */
void tx_draw_bottom_msg_texture(
	const tx_text_box_options_t *options, texture_array_t *message);
void tx_text_box(int pos, int msg_id, int header);
void tx_bottom_msg(const tx_text_box_options_t *options, int msg_id);
/* Returns bounds occupied by the shared bottom-message glyphs. Tutorial
 * regions place them in the footer and fail unless they fit inside it. */
bool tx_get_bottom_msg_bounds(
	const tx_text_box_options_t *options, int msg_id, SDL_Rect *bounds);
/* Same contract as tx_get_bottom_msg_bounds() for a borrowed message texture,
 * such as a tutorial step's own dismissal hint. */
bool tx_get_bottom_msg_texture_bounds(const tx_text_box_options_t *options,
                                      const texture_array_t *message,
                                      SDL_Rect *bounds);
void tx_free_level_text_textures(void);
void tx_set_and_allocate_msgs_array(int size);
/* Historical monochrome APIs retained for source compatibility. */
void tx_set_message_in_array(int pos, char *msg, int w, int h);
void tx_set_single_line_message(int position, const char *message);
/* Styled equivalents use the same storage and wrapping implementation. */
void tx_set_styled_message_in_array(
	int pos, const char *message, int width, int text_height,
	const tx_styled_text_options_t *options);
void tx_set_styled_single_line_message(
	int position, const char *message, int text_height,
	const tx_styled_text_options_t *options);
/* index is a byte offset kept at a valid UTF-8 boundary. False means incomplete
 * or rejected/failed input; failures do not replace the current texture. */
bool tx_draw_create_typewriter_text(texture_t **t, SDL_Rect r, const char *text,
                                    size_t *index, SDL_Color color);
tx_styled_text_t *tx_get_message_texture(int pos);
SDL_Rect         tx_get_text_box_wh(void);
/* Legacy monochrome helpers retained for fixed UI copy and external
 * compatibility. Prose that may contain architecture vocabulary must use
 * the styled-text API. */
texture_array_t *tx_create_text_box_message(
	const tx_text_box_options_t *options, const char *message);

/* Creates text in the selected tutorial box. This compatibility wrapper
 * explicitly enables architecture highlighting and authoring-prefix parsing.
 * The returned object owns its fragment textures and retains neither message
 * nor options pointers. */
tx_styled_text_t *tx_create_styled_text_box_message(
	const tx_text_box_options_t *options, const char *message,
	tx_text_layout_info_t *layout_info);

/* Styled text is not automatically architecture-highlighted. NULL options
 * disable both token highlighting and authoring-prefix parsing and use C_WHITE
 * for ordinary text. The message must be nonempty valid UTF-8. Creation retains
 * neither message nor options pointers. */
tx_styled_text_t *tx_create_styled_text(
	SDL_Rect content, int text_height, const char *message,
	const tx_styled_text_options_t *options,
	tx_text_layout_info_t *layout_info);
tx_styled_text_t *tx_create_styled_text_for_width(
	int content_width, int text_height, const char *message,
	const tx_styled_text_options_t *options);
/* Returns an owned copy with complete tutorial @directive lines removed and
 * adjacent blank lines normalized. Source text is never modified. */
bool tx_filter_tutorial_review_text(const char *source, char **filtered);

void tx_draw_styled_text(SDL_Rect content, int text_height,
						 const tx_styled_text_t *message, int vertical_offset);
/* Draws a bounded row range from a full styled message, for continuation pages. */
void tx_draw_styled_text_page(
	SDL_Rect content, int text_height, const tx_styled_text_t *message,
	int first_row);
/* Calculates bounds including content and every visible pulsed-fragment
 * destination. Visibility uses the original content-height row policy; bounds
 * are rounded outward with floor/ceil. vertical_growth must be finite and
 * nonnegative. This function does not change renderer state. Returns true
 * only when bounds is valid; on false, bounds is unchanged and must not be
 * used. */
bool tx_get_styled_text_pulsed_bounds(
	SDL_Rect content, int text_height, float vertical_growth,
	const tx_styled_text_t *message, SDL_Rect *bounds);
/* Applies vertical pulse geometry without changing fragment colors or alpha. */
void tx_draw_styled_text_pulsed(SDL_Rect content, int text_height,
								float vertical_growth,
								const tx_styled_text_t *message);

void tx_draw_styled_text_box_message(const tx_text_box_options_t *options,
									const tx_styled_text_t *message, int header);
/* Uses a caller-owned header texture while preserving the same box layout. */
void tx_draw_styled_text_box_message_with_header(
	const tx_text_box_options_t *options, const tx_styled_text_t *message,
	texture_t *header);
/* NULL-safe; releases every fragment texture and the owned row storage. */
void tx_free_styled_text(tx_styled_text_t *message);
/* Applies a render alpha modifier to every owned fragment texture. */
void tx_set_styled_text_alpha(tx_styled_text_t *message, Uint8 alpha);

/* Compatibility renderer for monochrome texture arrays. */
void tx_text_box_texture(const tx_text_box_options_t *options,
			 texture_array_t *message, int header);

enum gbl_msgs { TX_MSG_CLICKANY, TX_MSG_PRESSPLAY, TX_MSG_PRESSBACK };

enum header {
	TX_NONE,
	TX_SYSMES,
	TX_SYSNOT,
	TX_SYSWAR,
	TX_INS,
	TX_INS_FEEDBACK
};

/* Returns a borrowed shared header texture, refreshing the shared localized
 * set if needed. It remains valid until the next successful refresh or
 * destruction; the caller must not mutate or free it. */
texture_t *tx_get_header_texture(int header);

enum msgs {
	MSG0,
	MSG1,
	MSG2,
	MSG3,
	MSG4,
	MSG5,
	MSG6,
	MSG7,
	MSG8,
	MSG9,
	MSG10,
	MSG11,
	MSG12,
	MSG13,
	MSG14,
	MSG15,
	MSG16,
	MSG17,
	MSG18,
	MSG19,
	MSG20,
};

#endif
