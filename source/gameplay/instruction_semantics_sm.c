#include "gameplay/instruction_semantics_sm.h"
#include "semantic_ids.h"
#include <assert.h>
#include <stddef.h>

bool sm_add(int destination, int source, int *result)
{
	assert(result != NULL && "The result cannot be NULL");

	if (destination == NO_VALUE) {
		return false;
	}
	*result = destination + source;
	return true;
}

bool sm_compare(int destination, int source, int *difference)
{
	assert(difference != NULL && "The difference cannot be NULL");

	if (destination == NO_VALUE) {
		return false;
	}
	*difference = destination - source;
	return true;
}

int sm_zero_flag(int difference)
{
	return difference == 0 ? 1 : 0;
}

sm_branch_t sm_conditional_jump(int instruction_id, int zero_flag)
{
	if (zero_flag != 0 && zero_flag != 1) {
		return SM_BRANCH_UNDECIDED;
	}

	switch (instruction_id) {
	case JE:
		return zero_flag == 1 ? SM_BRANCH_TAKEN : SM_BRANCH_NOT_TAKEN;
	case JNE:
		return zero_flag == 0 ? SM_BRANCH_TAKEN : SM_BRANCH_NOT_TAKEN;
	default:
		return SM_BRANCH_UNDECIDED;
	}
}

bool sm_immediate_value(int operand_id, int *value)
{
	assert(value != NULL && "The value cannot be NULL");

	if (operand_id >= IMMUP0 && operand_id <= IMMUP10) {
		*value = operand_id - IMMUP0;
		return true;
	}
	if (operand_id >= IMMUP_1 && operand_id <= IMMUP_9) {
		*value = -(operand_id - IMMUP10);
		return true;
	}
	return false;
}

sm_completion_t sm_completion_checkpoint(bool output_satisfied,
	int remaining_input, bool within_code_limit)
{
	if (!output_satisfied || remaining_input != 0) {
		return SM_COMPLETION_PENDING;
	}
	if (!within_code_limit) {
		return SM_COMPLETION_EXCEEDS_CODE_LIMIT;
	}
	return SM_COMPLETION_SUCCESS;
}

sm_completion_t sm_program_end(bool output_satisfied, int output_count,
	int expected_count)
{
	if (output_count < expected_count) {
		return SM_COMPLETION_OUTPUT_INCOMPLETE;
	}
	return output_satisfied ? SM_COMPLETION_SUCCESS : SM_COMPLETION_PENDING;
}
