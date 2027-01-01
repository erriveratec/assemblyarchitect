#ifndef HEADLESS_EXECUTION_HX_H
#define HEADLESS_EXECUTION_HX_H

#include "gameplay/execution_context_ec.h"
#include "gameplay/win_condition_wc.h"

/*
 * Executes a borrowed player program one instruction at a time inside an
 * isolated execution context. Only the context is modified; the program,
 * visible registers, flags, buffers and code-line states are untouched.
 *
 * Without a goal the driver reports execution state only. With a goal it
 * applies the visible engine's output-prefix check and the shared
 * completion rules in instruction_semantics_sm at the same semantic
 * checkpoints: after an input read and after an output write.
 */

/* Expected outcome for one input sequence; built by hx_goal_init. */
typedef struct hx_goal_t {
	int expected[EC_VALUE_CAPACITY];
	int expected_count;
	int required_input_reads;
	int code_limit;	/* Maximum program line count. */
} hx_goal_t;

typedef enum hx_result_t {
	HX_EXECUTED,	/* One instruction completed; the context is RUNNING. */
	HX_COMPLETED,	/* Completion rules succeeded; the context is COMPLETED. */
	HX_PROGRAM_END,	/* No instruction remains and no outcome; FINISHED. */
	HX_BUDGET_EXHAUSTED,	/* The step budget is spent; no instruction ran. */
	HX_NOT_RUNNABLE,	/* NULL or uninitialized context, or terminal status. */
	/* The remaining results mark the context FAILED. */
	HX_INVALID_INSTRUCTION,	/* Missing line, unknown instruction or position. */
	HX_INVALID_OPERAND,	/* Operand missing or not executable here. */
	HX_UNINITIALIZED_REGISTER,
	HX_INVALID_FLAG,	/* JE/JNE before ZF was set. */
	HX_INPUT_EXHAUSTED,	/* IB read with no input remaining. */
	HX_OUTPUT_FULL,	/* OB write beyond EC_VALUE_CAPACITY. */
	HX_INVALID_JUMP_TARGET,	/* A taken jump does not resolve to one label. */
	/* Goal results, matching the visible engine's operation flags. */
	HX_INVALID_OUTPUT,	/* Output is not a prefix of the expected output. */
	HX_OUTPUT_INCOMPLETE,	/* Program ended with output shorter than expected. */
	HX_EXCEEDS_CODE_LIMIT	/* Output satisfied, but the program is too long. */
} hx_result_t;

/*
 * Builds the expected output and required input reads for config and input
 * with the shared win-condition functions. goal is caller-owned.
 */
wc_result_t hx_goal_init(hx_goal_t *goal, const wc_config_t *config,
	const int *input, int input_count, int code_limit);

/*
 * Executes the instruction at context->instruction_position and advances
 * the position, or moves it to the resolved label for a taken jump. On
 * failure or completion the position stays on that instruction; an input
 * value consumed before a later operand fails stays consumed, as in
 * gameplay. goal is borrowed and may be NULL to skip completion checks.
 */
hx_result_t hx_step(ec_context_t *context, const hx_goal_t *goal);

#endif
