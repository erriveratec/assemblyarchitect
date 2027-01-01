#ifndef HEADLESS_EXECUTION_HX_H
#define HEADLESS_EXECUTION_HX_H

#include "gameplay/execution_context_ec.h"

/*
 * Executes a borrowed player program one instruction at a time inside an
 * isolated execution context. Only the context is modified; the program,
 * visible registers, flags, buffers and code-line states are untouched.
 *
 * The driver reports execution state only. Reaching the end of the program
 * is not level success, and output correctness is not checked here.
 */

typedef enum hx_result_t {
	HX_EXECUTED,	/* One instruction completed; the context is RUNNING. */
	HX_PROGRAM_END,	/* No instruction remains; the context is FINISHED. */
	HX_BUDGET_EXHAUSTED,	/* The step budget is spent; no instruction ran. */
	HX_NOT_RUNNABLE,	/* NULL or uninitialized context, or terminal status. */
	/* The remaining results mark the context FAILED. */
	HX_INVALID_INSTRUCTION,	/* Missing line, unknown instruction or position. */
	HX_INVALID_OPERAND,	/* Operand missing or not executable here. */
	HX_UNINITIALIZED_REGISTER,
	HX_INVALID_FLAG,	/* JE/JNE before ZF was set. */
	HX_INPUT_EXHAUSTED,	/* IB read with no input remaining. */
	HX_OUTPUT_FULL,	/* OB write beyond EC_VALUE_CAPACITY. */
	HX_INVALID_JUMP_TARGET	/* A taken jump does not resolve to one label. */
} hx_result_t;

/*
 * Executes the instruction at context->instruction_position and advances
 * the position, or moves it to the resolved label for a taken jump. On
 * failure the position stays on the failing instruction; an input value
 * consumed before a later operand fails stays consumed, as in gameplay.
 */
hx_result_t hx_step(ec_context_t *context);

#endif
