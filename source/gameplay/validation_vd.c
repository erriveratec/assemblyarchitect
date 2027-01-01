#include <stddef.h>
#include <string.h>

#include "gameplay/validation_vd.h"

/* Generous enough for loops over every input value; bounds infinite loops. */
#define VD_STEPS_PER_LINE_AND_INPUT 64
#define VD_MAX_STEP_BUDGET 1000000
/* Fresh draws tried before a duplicate case is skipped. */
#define VD_GENERATION_ATTEMPTS 8

/* xorshift32; returns a nonnegative int like rand(). */
static int vd_random(void *state)
{
	uint32_t *x = state;
	*x ^= *x << 13;
	*x ^= *x >> 17;
	*x ^= *x << 5;
	return (int)(*x >> 1);
}

static int step_budget(int line_count, int input_count)
{
	long long budget = ((long long)line_count + 1) *
		((long long)input_count + 1) * VD_STEPS_PER_LINE_AND_INPUT;
	return budget > VD_MAX_STEP_BUDGET ? VD_MAX_STEP_BUDGET : (int)budget;
}

static bool is_duplicate(const vd_session_t *session, const int *input,
	int count)
{
	for (int i = 0; i < session->history_count; i++) {
		if (memcmp(session->history[i], input,
			   (size_t)count * sizeof(*input)) == 0) {
			return true;
		}
	}
	return false;
}

static vd_status_t fail(vd_session_t *session, vd_status_t status)
{
	session->status = status;
	session->case_active = false;
	ec_clear(&session->context);
	return status;
}

/*
 * Generates the next distinct case. Stop-based inputs cycle the forced
 * value through its valid positions. Returns false when the case is a
 * repeated duplicate and should be skipped.
 */
static bool generate_case(vd_session_t *session, int *input, int *count,
	ig_result_t *result)
{
	const input_properties_t *properties = &session->request.input;
	int slots = ig_forced_slot_count(properties);
	int slot = slots > 0 ? session->next_case % slots : -1;

	for (int attempt = 0; attempt < VD_GENERATION_ATTEMPTS; attempt++) {
		*result = ig_generate_values(properties, slot, vd_random,
			&session->random_state, input, EC_VALUE_CAPACITY, count);
		if (*result != IG_OK || !is_duplicate(session, input, *count)) {
			return true;
		}
	}
	return false;
}

static vd_status_t start_case(vd_session_t *session)
{
	while (session->next_case < session->request.case_count) {
		int *input = session->history[session->history_count];
		int count = 0;
		ig_result_t generated;
		bool distinct = generate_case(session, input, &count,
			&generated);
		session->next_case++;
		if (generated != IG_OK) {
			return fail(session, VD_UNAVAILABLE);
		}
		if (!distinct) {
			session->cases_skipped++;
			continue;
		}
		session->history_count++;

		const vd_request_t *request = &session->request;
		if (hx_goal_init(&session->goal, &request->condition, input,
				 count, request->code_limit) != WC_RESULT_OK ||
		    ec_init(&session->context, request->program, input, count,
			    step_budget(cp_count(request->program), count)) !=
			    EC_OK) {
			return fail(session, VD_UNAVAILABLE);
		}
		session->case_active = true;
		return VD_RUNNING;
	}
	return fail(session, session->cases_passed > 0 ? VD_PASSED :
		VD_UNAVAILABLE);
}

vd_status_t vd_begin(vd_session_t *session, const vd_request_t *request)
{
	if (session == NULL) {
		return VD_UNAVAILABLE;
	}
	memset(session, 0, sizeof(*session));
	session->status = VD_RUNNING;
	if (request == NULL || request->program == NULL ||
	    request->case_count < 1 || request->case_count > VD_MAX_CASES) {
		return fail(session, VD_UNAVAILABLE);
	}
	session->request = *request;
	session->random_state = request->seed != 0 ? request->seed :
		0x9E3779B9u;
	return start_case(session);
}

vd_status_t vd_advance(vd_session_t *session, int step_quota)
{
	if (session == NULL) {
		return VD_UNAVAILABLE;
	}
	for (; session->status == VD_RUNNING && step_quota > 0; step_quota--) {
		if (!session->case_active) {
			/* Defensive: a running session always has an active case. */
			return fail(session, VD_UNAVAILABLE);
		}
		hx_result_t result = hx_step(&session->context,
			&session->goal);
		if (result == HX_EXECUTED) {
			continue;
		}
		if (result == HX_COMPLETED) {
			session->cases_passed++;
			ec_clear(&session->context);
			session->case_active = false;
			start_case(session);
			continue;
		}
		if (result == HX_NOT_RUNNABLE) {
			return fail(session, VD_UNAVAILABLE);
		}
		vd_counterexample_t *counterexample = &session->counterexample;
		counterexample->case_index = session->next_case - 1;
		counterexample->input_count = session->context.input_count;
		memcpy(counterexample->input, session->context.input,
		       sizeof(counterexample->input));
		counterexample->reason = result;
		return fail(session, VD_COUNTEREXAMPLE);
	}
	return session->status;
}
