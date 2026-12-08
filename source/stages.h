#ifndef STAGES_H
#define STAGES_H

#include <SDL.h>
#include <SDL_mixer.h>
#include <stdbool.h>

extern bool g_quit;
extern int g_player;

int stage_level(int level);
/* Gives an active tutorial-review modal first refusal on Escape. */
bool stages_handle_tutorial_review_escape(void);
void stages_destroy_tutorial_review(void);

#endif
