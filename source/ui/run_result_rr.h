#ifndef RUN_RESULT_RR_H
#define RUN_RESULT_RR_H

#include <stdbool.h>

typedef enum run_result_action_t {
	RUN_RESULT_ACTION_NONE = 0,
	RUN_RESULT_ACTION_BACK,
	RUN_RESULT_ACTION_CONTINUE,
	RUN_RESULT_ACTION_INSPECT
} run_result_action_t;

bool rr_initialize(void);
void rr_destroy(void);

bool rr_is_valid_operation(int operation_id);
run_result_action_t rr_update(int operation_id);
void rr_render(int operation_id);

void rr_reset_state(void);

#endif
