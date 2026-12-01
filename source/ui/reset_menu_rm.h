#ifndef RESET_MENU_RM_H
#define RESET_MENU_RM_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>


/* Requires initialized localization. Repeated calls keep coherent assets and
 * refresh only when the localization revision has changed. */
bool rm_init_rst_menu(void);
/* Releases reset-dialog assets and state; safe before init or after failure. */
void rm_destroy_rst_menu(void);
void rm_render_rst_menu(bool show_menu);
void rm_set_rst_menu(bool state);
bool rm_chk_rst_menu_state(void);
bool rm_chk_rst_menu_btns(bool show_menu);
#endif
