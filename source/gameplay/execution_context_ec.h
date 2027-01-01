#ifndef EXECUTION_CONTEXT_EC_H
#define EXECUTION_CONTEXT_EC_H

#include <stdbool.h>
#include "code_program_cp.h"

/*
 * Isolated execution state for running a player program without touching
 * visible registers, flags, buffers or code-line execution markers.
 *
 * The context is a data container: it owns only its fixed-size storage and
 * borrows the program read-only. It performs no instruction semantics and no
 * completion decisions.
 */

/* Architectural registers RAX..RDI; indexed by register id - RAX. */
#define EC_REGISTER_COUNT 5
/* Bounds input and output storage; levels currently use at most 10 inputs. */
#define EC_VALUE_CAPACITY 64

typedef enum ec_result_t {
	EC_OK,
	EC_INVALID_ARGUMENT,
	EC_CAPACITY_EXCEEDED
} ec_result_t;

typedef enum ec_status_t {
	EC_STATUS_READY,
	EC_STATUS_RUNNING,
	EC_STATUS_FINISHED,	/* No instruction remains; not necessarily success. */
	EC_STATUS_COMPLETED,	/* The shared completion rules reported success. */
	EC_STATUS_FAILED,
	EC_STATUS_BUDGET_EXHAUSTED
} ec_status_t;

typedef struct ec_context_t {
	const code_program_t *program;	/* Borrowed; never modified. */
	int registers[EC_REGISTER_COUNT];	/* NO_VALUE when unset. */
	int zero_flag;	/* NO_VALUE when unset. */
	int input[EC_VALUE_CAPACITY];	/* Copied at initialization. */
	int input_count;
	int input_position;	/* Next input index to read. */
	int output[EC_VALUE_CAPACITY];
	int output_count;	/* Also the next output write position. */
	int instruction_position;	/* Index into program; never a line state. */
	int steps;
	int step_budget;
	ec_status_t status;
} ec_context_t;

/*
 * Initializes the context, copies input_count values from input and
 * borrows program. input may be NULL only when input_count is 0. On failure
 * the context is left cleared and safe to clear again.
 */
ec_result_t ec_init(ec_context_t *context, const code_program_t *program,
	const int *input, int input_count, int step_budget);

/* Restores the initial semantic state; keeps program, input and budget. */
void ec_reset(ec_context_t *context);

/* Forgets the borrowed program and zeroes all state. Owns nothing to free. */
void ec_clear(ec_context_t *context);

/* Returns the storage for a register id, or NULL if id is not a register. */
int *ec_register_slot(ec_context_t *context, int register_id);

#endif
