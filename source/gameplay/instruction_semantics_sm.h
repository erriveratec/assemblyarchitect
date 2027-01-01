#ifndef INSTRUCTION_SEMANTICS_SM_H
#define INSTRUCTION_SEMANTICS_SM_H

#include <stdbool.h>

/*
 * Pure instruction semantics shared by execution engines.
 *
 * Values use NO_VALUE for an unset register or flag. These functions
 * do not read or modify gameplay, graphical or audio state; callers
 * own storage, commit timing and error reporting.
 */

typedef enum {
	SM_BRANCH_UNDECIDED,
	SM_BRANCH_TAKEN,
	SM_BRANCH_NOT_TAKEN
} sm_branch_t;

/*
 * ADD: stores destination + source in *result. Returns false and leaves
 * *result unchanged when the destination is unset.
 */
bool sm_add(int destination, int source, int *result);

/*
 * CMP: stores destination - source in *difference. Returns false and
 * leaves *difference unchanged when the destination is unset.
 */
bool sm_compare(int destination, int source, int *difference);

/* Returns the zero flag for a CMP difference: 1 when zero, otherwise 0. */
int sm_zero_flag(int difference);

/*
 * Decides a JE or JNE from the zero flag. Returns SM_BRANCH_UNDECIDED
 * when the flag is neither 0 nor 1 or the instruction is not JE/JNE.
 */
sm_branch_t sm_conditional_jump(int instruction_id, int zero_flag);

/*
 * Stores the value of an immediate operand in *value: IMMUP0..IMMUP10
 * are 0..10 and IMMUP_1..IMMUP_9 are -1..-9. Returns false and leaves
 * *value unchanged for any other operand id.
 */
bool sm_immediate_value(int operand_id, int *value);

#endif
