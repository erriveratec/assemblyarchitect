#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include "mouse_ms.h"
#include "sdl_config.h"
#include "aux.h"
#include "stages.h"
#include "levels_lv.h"
#include "stage_buttons_sb.h"
#include "dimensions_dm.h"
#include "storage/save_sv.h"
#include "storage/preferences_pf.h"
#include "text_tx.h"
#include "instruction_window_iw.h"
#include "registers_rg.h"
#include "buffers_bf.h"
#include "game_mechanics_mc.h"
#include "ui/run_result_rr.h"
#include "code_window_cw.h"
#include "immediates_im.h"
#include "ui/escape_menu_em.h"
#include "ui/reset_menu_rm.h"
#include "ui/instruction_feedback_if.h"
#include "ui/screens/title_screen_ts.h"
#include "ui/screens/select_player_sp.h"
#include "ui/screens/select_sector_ss.h"
#include "ui/screens/select_level_sl.h"
#include "media/audio_au.h"
#include "localization_l10n.h"
#include "level_text_lt.h"
#include "tutorial_tr.h"

#define BG_COLOR_BLACK 0x000000FF
#define BG_COLOR_RED 0xFF0000FF
#define BG_COLOR_GREEN 0x00FF00FF

static bool initialize_game_assets(const char *preference_path);

/* Function: initialize_game_assets
 * ----------------------------------------------------------------------------
 * Initializes the assets of the game
 *
 * Arguments:
 * 	Void.
 *
 * Return:
 *	LV_STUDIO_SCREEN
 */
static bool initialize_game_assets(const char *preference_path)
{
	if (!em_init_escape_menu(preference_path)) {
		return false;
	}
	if (!rm_init_rst_menu()) {
		return false;
	}
	sb_init_ret_btn();
	sb_init_rst_btn();
	tx_init_global_msgs();
	if (!iw_init_ins_box() || !rg_init_reg_texture()) {
		return false;
	}
	bf_init_buffer_assets();
	if (!rr_initialize()) {
		return false;
	}
	cw_init_code_window_texture();
	if (!im_init_imm_assets()) {
		return false;
	}
	char feedback_english_path[512], feedback_spanish_path[512];
	ax_get_resource_path(feedback_english_path, sizeof(feedback_english_path),
	                     "data/operand_feedback.cfg");
	ax_get_resource_path(feedback_spanish_path, sizeof(feedback_spanish_path),
	                     "data/operand_feedback_es.cfg");
	if (!ifb_init(feedback_english_path, feedback_spanish_path)) {
		return false;
	}
	return true;
}

int main(int argc, char *args[])
{
	int logical_width = dm_get_logical_width();
	int logical_height = dm_get_logical_height();

	if (init_sdl(logical_width, logical_height, argc, args) == FAIL){
		printf("SDL could not be initialized");
		return FAIL;
	}
	char preference_path_buffer[512] = {0};
	const char *preference_path = preference_path_buffer;
	if (!ax_get_user_data_path(preference_path_buffer,
	                           sizeof(preference_path_buffer),
	                           PF_PREFERENCE_FILENAME)) {
		SDL_Log("Could not resolve the writable preferences path");
	}
	char english_path[512], spanish_path[512];
	ax_get_resource_path(english_path, sizeof(english_path), "data/locales/en.cfg");
	ax_get_resource_path(spanish_path, sizeof(spanish_path), "data/locales/es.cfg");
	if (l10n_init(english_path, spanish_path) != L10N_OK) {
		close_sdl();
		return FAIL;
	}
	pf_preferences_t preferences;
	pf_default_preferences(&preferences);
	if (*preference_path != '\0') {
		pf_status_t preference_status =
			pf_load_preferences(preference_path, &preferences);
		if (preference_status == PF_OK) {
			l10n_status_t language_status =
				l10n_set_language(preferences.language);
			if (language_status != L10N_OK) {
				SDL_Log("Stored language '%s' is unavailable; using English",
				        l10n_language_code(preferences.language));
			}
		} else if (preference_status != PF_MISSING) {
			SDL_Log("Preferences could not be loaded (%s); using defaults",
			        pf_status_name(preference_status));
		}
	}
	tr_set_tutorials_enabled(preferences.tutorials_enabled);
	if (LV_SECTOR_2_START != LT_IMPLEMENTED_LEVEL_COUNT) {
		fprintf(stderr, "Level-text coverage does not match implemented sectors\n");
		l10n_shutdown();
		close_sdl();
		return FAIL;
	}
	char level_text_root[512];
	ax_get_resource_path(level_text_root, sizeof(level_text_root),
	                     "data/levels");
	if (!lt_init(level_text_root)) {
		l10n_shutdown();
		close_sdl();
		return FAIL;
	}
	SDL_PixelFormat *format = g_screen->format;

	au_init_audio();

	au_load_audio_media();
	load_media();
	sv_save_init_default();
	if (!initialize_game_assets(preference_path)) {
		stages_destroy_tutorial_review();
		sb_destroy_tutorial_review_btn();
		ifb_destroy();
		tx_destroy_global_msgs();
		im_destroy_imm_assets();
		iw_destroy_ins_box();
		rg_destroy_value_boxes();
		rg_destroy_reg_texture();
		rm_destroy_rst_menu();
		em_destroy_escape_menu();
		cw_destroy_code_window_assets();
		lt_shutdown();
		l10n_shutdown();
		return FAIL;
	}

	int sleep = 0;
	int state = LV_STUDIO_SCREEN;
	int level = LV_NO_LEVEL;
	int stage = LV_NO_STAGE;
	Uint64 studio_screen_time = SDL_GetTicks64();
	ms_init_mouse();

	bool quit_game = false;

	while (quit_game == false){
		
		Uint64 next_game_tick = SDL_GetTicks64();
		ms_clear_mouse_values();
		bool escape_menu_was_active = em_get_escape_state();
		
		// Check for new events every frame
		SDL_Event event;
	
		bool key_pressed = false;
		bool escape_menu_escape_handled = false;

		while (SDL_PollEvent(&event)){
			/* SDL logical sizing maps mouse button and motion coordinates to the canvas. */
			switch (event.type){
				case SDL_MOUSEBUTTONDOWN:
					ms_mouse_button_handler(event);	
					break;
				case SDL_MOUSEBUTTONUP:
					ms_mouse_button_handler(event);	
					break;
				case SDL_MOUSEMOTION:
					ms_mouse_motion_handler(event);
					break;
				case SDL_MOUSEWHEEL:
					ms_mouse_wheel_handler(event);
					break;
				case SDL_QUIT:
					quit_game = true;
					break;
				case SDL_WINDOWEVENT:
					switch (event.window.event) {
					case SDL_WINDOWEVENT_SIZE_CHANGED:
					case SDL_WINDOWEVENT_RESIZED:
							if (sdl_handle_window_size_changed(
							        event.window.data1, event.window.data2) != SUCCESS) {
								SDL_Log("Non-fatal window resize update failed for %dx%d: %s",
								        event.window.data1, event.window.data2,
								        SDL_GetError());
							}
						break;
#if SDL_VERSION_ATLEAST(2, 0, 18)
					case SDL_WINDOWEVENT_DISPLAY_CHANGED:
							if (sdl_handle_display_changed() != SUCCESS) {
								SDL_Log("Non-fatal display-change handling failed");
							}
						break;
#endif
					case SDL_WINDOWEVENT_MOVED:
							if (sdl_handle_window_moved(
							        event.window.data1, event.window.data2) != SUCCESS) {
								SDL_Log("Non-fatal window position update failed");
							}
						break;
					default:
						break;
					}
					break;
				case SDL_KEYDOWN:
						if (event.key.keysym.sym != SDLK_ESCAPE) {
							key_pressed = true;
						}
						if (!escape_menu_escape_handled &&
						    event.key.repeat == 0 &&
						    event.key.keysym.sym == SDLK_ESCAPE) {
							escape_menu_escape_handled =
								stages_handle_tutorial_review_escape() ||
								em_handle_escape_key();
						}
					break;
				default:
					break;
			}
		}
		bool escape_menu_active_after_events = em_get_escape_state();
		bool escape_menu_owns_input = em_owns_frame_input(
			escape_menu_was_active, escape_menu_active_after_events);
		bool escape_menu_exit_requested = false;
		if (escape_menu_active_after_events &&
		    !escape_menu_escape_handled) {
			escape_menu_exit_requested =
				em_update_escape_menu(true) == ESC_MENU_EXIT;
		}
		bool escape_menu_active_after_update = em_get_escape_state();
		bool escape_menu_closed_this_frame = escape_menu_owns_input &&
			!escape_menu_active_after_update;
		if (escape_menu_exit_requested) {
			quit_game = true;
		}
		if (escape_menu_owns_input) {
			ms_consume_pointer_input(escape_menu_closed_this_frame);
			key_pressed = false;
		}
		// I/O handling
		const Uint8 *keystate = SDL_GetKeyboardState(NULL);
		static const Uint8 no_keys[SDL_NUM_SCANCODES] = {0};
		if (escape_menu_owns_input) {
			keystate = no_keys;
		}
		// Draw background
		SDL_RenderClear(g_renderer);
		// before color define as 0x000000FF
		Uint32 color = SDL_MapRGBA(format, 0, 0, 0, 0); // black
		SDL_FillRect(g_screen, NULL, color);
		
		if (!escape_menu_exit_requested) {
			switch (state){
			case LV_STUDIO_SCREEN:
				state = ts_stage_studio(studio_screen_time, 
									 SDL_GetTicks64(), 
									 key_pressed);
				break;
			case LV_TITLE_SCREEN:
				state = ts_stage_title(keystate);
				break;
			case LV_SELECT_PLAYER_SCREEN:
				state = sp_stage_select_player();
				break;
			case LV_SELECT_SECTOR:
				state = stage_select_sector_ss();
				break;
			case LV_SECTOR_0:
				stage = sl_select_level_sector_0();
				if (stage != LV_SELECT_SECTOR &&
					stage != LV_SECTOR_0){
					state = LV_INITIALIZE_LEVEL;
					level = stage;
				} else {
					state = stage;
				}
				break;
			case LV_SECTOR_1:
				stage = sl_select_level_sector_1();
				if (stage != LV_SELECT_SECTOR &&
					stage != LV_SECTOR_1){
					state = LV_INITIALIZE_LEVEL;
					level = stage;
				} else {
					state = stage;
				}
				break;
			case LV_INITIALIZE_LEVEL:
				init_level(level);
				state = LV_PLAY_LEVEL;
				break;
			case LV_PLAY_LEVEL:
				state = stage_level(level);
				break;
			}
		}
		SDL_UpdateTexture(g_screen_texture,
						  NULL,
						  g_screen->pixels,
						  g_screen->w * sizeof(Uint32));

		SDL_RenderCopy(g_renderer, 
					   g_screen_texture,
					   NULL, 
					   NULL);
		em_render_escape_menu(em_get_escape_state());

		// draw to the display
		SDL_RenderPresent(g_renderer);
		
		// time it takes to render frame in milliseconds
		next_game_tick += 1000/60;
		sleep = next_game_tick - SDL_GetTicks64();
		if (sleep >= 0){
			SDL_Delay(sleep);
		}
	}
	rr_destroy();
	stages_destroy_tutorial_review();
	sb_destroy_tutorial_review_btn();
	ifb_destroy();
	tx_destroy_global_msgs();
	im_destroy_imm_assets();
	cw_destroy_code_window_assets();
	iw_destroy_instruction_list();
	iw_destroy_ins_box();
	rg_destroy_value_boxes();
	rg_destroy_register_list();
	rg_destroy_reg_texture();
	cw_destroy_renderer_assets();
	rm_destroy_rst_menu();
	em_destroy_escape_menu();
	lt_shutdown();
	l10n_shutdown();
	return SUCCESS;
}

