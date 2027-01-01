#ifndef VALIDATION_VD_H
#define VALIDATION_VD_H

#include <stdbool.h>
#include <stdint.h>

#include "gameplay/headless_execution_hx.h"
#include "gameplay/input_generation_ig.h"

/*
 * Runs a borrowed player program headlessly against additional inputs
 * generated from the level's input properties. Each case is judged only by
 * hx_step with a goal from hx_goal_init; this module makes no output or
 * completion decisions of its own. Random values come from a local
 * generator seeded by the request, so validation is reproducible and never
 * touches rand() or any visible gameplay state.
 */

#define VD_DEFAULT_CASE_COUNT 5
#define VD_MAX_CASES 8

typedef struct vd_request_t {
	const code_program_t *program;	/* Borrowed; never modified. */
	input_properties_t input;
	wc_config_t condition;
	int code_limit;	/* Maximum program line count. */
	int case_count;	/* 1..VD_MAX_CASES. */
	uint32_t seed;
} vd_request_t;

typedef enum vd_status_t {
	VD_RUNNING,	/* Call vd_advance again. */
	VD_PASSED,	/* Every generated case completed successfully. */
	VD_COUNTEREXAMPLE,	/* A case failed; see counterexample. */
	VD_UNAVAILABLE	/* Invalid request or inputs that cannot be judged. */
} vd_status_t;

typedef struct vd_counterexample_t {
	int case_index;	/* 0-based generated case, counting skipped ones. */
	int input[EC_VALUE_CAPACITY];
	int input_count;
	hx_result_t reason;	/* The hx_step result that ended the case. */
} vd_counterexample_t;

/* Caller-owned; needs no cleanup. Read status, counts and counterexample. */
typedef struct vd_session_t {
	vd_status_t status;
	int cases_passed;
	int cases_skipped;	/* Duplicates of earlier cases, not executed. */
	vd_counterexample_t counterexample;	/* Valid for VD_COUNTEREXAMPLE. */

	/* Private state. */
	vd_request_t request;
	uint32_t random_state;
	int next_case;
	bool case_active;
	int history[VD_MAX_CASES][EC_VALUE_CAPACITY];
	int history_count;
	hx_goal_t goal;
	ec_context_t context;
} vd_session_t;

/* Copies request into session and prepares the first case. */
vd_status_t vd_begin(vd_session_t *session, const vd_request_t *request);

/*
 * Executes at most step_quota instructions across cases, stopping at the
 * first failing case. Returns VD_RUNNING while work remains.
 */
vd_status_t vd_advance(vd_session_t *session, int step_quota);

#endif
