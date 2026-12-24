#ifndef ARROW_AR_H
#define ARROW_AR_H
#include<stdio.h>
#include<stdlib.h>
#include"draw_dw.h"

extern texture_t *g_lv_arrow;
extern texture_t *g_ib_arrow;
extern texture_t *g_ob_arrow;
extern texture_t *g_exec_arrow;
extern texture_t *g_reg_arrow;
extern texture_t *g_imm_up_arrow;

typedef struct arrow_t{
	int arrow_id;
	SDL_Rect box;
	int startx;
	int starty;
	int travel;
	int dir;
	bool in_place;
	bool visible;
	bool motion_initialized;
	bool progress_from_positive_side;
	bool highlight_progress_inverted;
	/* Standalone pulse in the same animation-limit range as UI highlights. */
	dw_pulse_t motion_pulse;
	/* Execution arrow offset from the first code row, so it scrolls with code. */
	int code_offset_y;
	texture_t *texture;
} arrow_t;

enum arrow_id{
	AR_INS,
	AR_INS_MINUS,
	AR_DROP,
	AR_PLAY,
	AR_STEP,
	AR_FAST,
	AR_CODE,
	AR_DEL,
	AR_OP2,
	AR_ERROR,
	AR_CHALLENGE,
	AR_IB,
	AR_OB,
	AR_EXEC,
	AR_REG,
	AR_ZF,
	AR_IMM_UP,
	ARROW_ID_COUNT
};

void ar_init_arrow(int arrow_id);
void ar_initialize_arrows(void);
void ar_display_arrow(int arrow_id, float animation_limit);
void ar_hide_execution_arrow(void);
void ar_reset_execution_arrow(void);
bool ar_move_execution_arrow(int instruction_number);
SDL_Rect ar_get_arrow_wh(void);

enum movement{
	AR_MOV_MIN,
	AR_UP,
	AR_DOWN,
	AR_LEFT,
	AR_RIGHT,
	AR_MOV_MAX
};

#endif

