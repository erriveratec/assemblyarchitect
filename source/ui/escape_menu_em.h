#ifndef ESCAPE_MENU_EM_H
#define ESCAPE_MENU_EM_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <SDL.h>

typedef enum EscapeMenuAction {
	ESC_MENU_NONE,
	ESC_MENU_RESUME,
	ESC_MENU_FULLSCREEN,
	ESC_MENU_EXIT
} EscapeMenuAction;

typedef enum EscapeMenuButton {
	EM_BUTTON_RESUME,
	EM_BUTTON_FULLSCREEN,
	EM_BUTTON_EXIT,
	EM_BUTTON_LANGUAGE,
	EM_BUTTON_LANGUAGE_ENGLISH,
	EM_BUTTON_LANGUAGE_SPANISH,
	EM_BUTTON_BACK,
	EM_BUTTON_SETTINGS,
	EM_BUTTON_TUTORIALS,
	EM_BUTTON_SETTINGS_BACK
} EscapeMenuButton;

typedef enum EscapeMenuView {
	ESC_MENU_VIEW_MAIN,
	ESC_MENU_VIEW_LANGUAGE,
	ESC_MENU_VIEW_SETTINGS
} EscapeMenuView;

void em_toggle_escape_menu(void);
/* Returns true when Escape is consumed; submenu views return to their parent. */
bool em_handle_escape_key(void);
bool em_get_escape_state(void);
EscapeMenuView em_get_menu_view(void);
bool em_owns_frame_input(bool was_active, bool is_active);
/* Requires localization. Builds transactionally; repeated calls rebuild, and
 * failure preserves existing assets. Buttons own their label textures. The
 * preference path is borrowed until destroy; NULL disables persistence. An
 * empty path retries user-data path resolution on each effective preference
 * change (language or tutorials), not during rendering. */
bool em_init_escape_menu(const char *preference_path);
/* Requires initialized menu assets and localization. Rebuilds the localized
 * text for the current view, language, and display mode; failure preserves all
 * existing assets and success preserves visibility and button state. */
bool em_refresh_escape_menu_text(void);
/* Releases menu buttons and owned textures; safe before init or after teardown. */
void em_destroy_escape_menu(void);
void em_render_escape_menu(bool show_menu);
int em_update_escape_menu(bool show_menu);
/* Returns the shared logical-canvas frame used by every escape-menu view. */
SDL_Rect em_get_menu_rect(void);
/* Pure candidate-frame validation for every view, including the shared maximum
 * hover scale/lift and 12 logical pixels of content clearance on each side.
 * Invalid/overflowing frames fail; no assets or interaction state are read. */
bool em_menu_rect_contains_buttons(SDL_Rect menu);
/* Returns logical-canvas geometry for a button in its owning view. */
SDL_Rect em_get_button_rect(EscapeMenuButton button);

//void sb_display_escape_menu(bool menu_variable_state);


#endif
