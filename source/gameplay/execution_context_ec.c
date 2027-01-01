#include "gameplay/execution_context_ec.h"
#include "semantic_ids.h"
#include <stddef.h>
#include <string.h>

_Static_assert(EC_REGISTER_COUNT == REG_MAX - REG_MIN - 1,
	"EC_REGISTER_COUNT must match the architectural register ids");

ec_result_t ec_init(ec_context_t *context, const code_program_t *program,
	const int *input, int input_count, int step_budget)
{
	if (context == NULL) {
		return EC_INVALID_ARGUMENT;
	}
	ec_clear(context);

	if (program == NULL || input_count < 0 || step_budget <= 0 ||
	    (input == NULL && input_count > 0)) {
		return EC_INVALID_ARGUMENT;
	}
	if (input_count > EC_VALUE_CAPACITY) {
		return EC_CAPACITY_EXCEEDED;
	}

	context->program = program;
	if (input_count > 0) {
		memcpy(context->input, input, (size_t)input_count * sizeof(int));
	}
	context->input_count = input_count;
	context->step_budget = step_budget;
	ec_reset(context);
	return EC_OK;
}

void ec_reset(ec_context_t *context)
{
	if (context == NULL) {
		return;
	}
	for (int i = 0; i < EC_REGISTER_COUNT; i++) {
		context->registers[i] = NO_VALUE;
	}
	context->zero_flag = NO_VALUE;
	context->input_position = 0;
	memset(context->output, 0, sizeof(context->output));
	context->output_count = 0;
	context->instruction_position = 0;
	context->steps = 0;
	context->status = EC_STATUS_READY;
}

void ec_clear(ec_context_t *context)
{
	if (context == NULL) {
		return;
	}
	memset(context, 0, sizeof(*context));
	context->program = NULL;
	ec_reset(context);
}

int *ec_register_slot(ec_context_t *context, int register_id)
{
	if (context == NULL || register_id <= REG_MIN ||
	    register_id >= REG_MAX) {
		return NULL;
	}
	return &context->registers[register_id - REG_MIN - 1];
}
