#include "gameplay/headless_execution_hx.h"
#include "gameplay/instruction_semantics_sm.h"
#include "control_flow_cf.h"
#include "semantic_ids.h"
#include <stddef.h>

static bool is_register(int operand_id)
{
	return operand_id > REG_MIN && operand_id < REG_MAX;
}

/* Mirrors the operand shapes that editing can build for MOV, ADD and CMP. */
static bool has_executable_operands(const code_line_t *line)
{
	if (line->op1 == NULL || line->op2 == NULL) {
		return false;
	}
	int destination = line->op1->id;
	int source = line->op2->id;
	int immediate = 0;

	if (destination == OB) {
		return line->ins->id == MOV && is_register(source);
	}
	if (!is_register(destination)) {
		return false;
	}
	return is_register(source) || source == IB ||
	       sm_immediate_value(source, &immediate);
}

static hx_result_t read_source(ec_context_t *context, int source_id,
	int *value)
{
	if (source_id == IB) {
		if (context->input_position >= context->input_count) {
			return HX_INPUT_EXHAUSTED;
		}
		*value = context->input[context->input_position++];
		return HX_EXECUTED;
	}
	if (sm_immediate_value(source_id, value)) {
		return HX_EXECUTED;
	}
	int *slot = ec_register_slot(context, source_id);
	if (slot == NULL) {
		return HX_INVALID_OPERAND;
	}
	if (*slot == NO_VALUE) {
		return HX_UNINITIALIZED_REGISTER;
	}
	*value = *slot;
	return HX_EXECUTED;
}

static hx_result_t operate(ec_context_t *context, const code_line_t *line)
{
	if (!has_executable_operands(line)) {
		return HX_INVALID_OPERAND;
	}

	/* The source is read, and input consumed, before the destination is
	 * checked, matching the visible engine's operand order. */
	int source = 0;
	hx_result_t result = read_source(context, line->op2->id, &source);
	if (result != HX_EXECUTED) {
		return result;
	}

	if (line->op1->id == OB) {
		if (context->output_count >= EC_VALUE_CAPACITY) {
			return HX_OUTPUT_FULL;
		}
		context->output[context->output_count++] = source;
		return HX_EXECUTED;
	}

	int *destination = ec_register_slot(context, line->op1->id);
	int value = 0;
	switch (line->ins->id) {
	case MOV:
		*destination = source;
		return HX_EXECUTED;
	case ADD:
		if (!sm_add(*destination, source, &value)) {
			return HX_UNINITIALIZED_REGISTER;
		}
		*destination = value;
		return HX_EXECUTED;
	case CMP:
		if (!sm_compare(*destination, source, &value)) {
			return HX_UNINITIALIZED_REGISTER;
		}
		context->zero_flag = sm_zero_flag(value);
		return HX_EXECUTED;
	default:
		return HX_INVALID_INSTRUCTION;
	}
}

static hx_result_t jump(ec_context_t *context, const code_line_t *line,
	int *next_position)
{
	if (line->ins->id != JMP) {
		switch (sm_conditional_jump(line->ins->id, context->zero_flag)) {
		case SM_BRANCH_NOT_TAKEN:
			return HX_EXECUTED;
		case SM_BRANCH_TAKEN:
			break;
		default:
			return HX_INVALID_FLAG;
		}
	}

	code_line_t *target = NULL;
	if (cf_resolve_jump(context->program, line, &target) !=
	    CF_VALID_TARGET) {
		return HX_INVALID_JUMP_TARGET;
	}
	int target_position = cp_index_of(context->program, target);
	if (target_position < 0) {
		return HX_INVALID_JUMP_TARGET;
	}
	/* The label itself executes next as a no-op, as in the visible engine. */
	*next_position = target_position;
	return HX_EXECUTED;
}

static hx_result_t execute_line(ec_context_t *context, int *next_position)
{
	const code_line_t *line = cp_get(context->program,
		context->instruction_position);
	if (line == NULL || line->ins == NULL) {
		return HX_INVALID_INSTRUCTION;
	}

	switch (line->ins->id) {
	case MOV:
	case ADD:
	case CMP:
		return operate(context, line);
	case LABEL:
		return HX_EXECUTED;
	case JMP:
	case JE:
	case JNE:
		return jump(context, line, next_position);
	default:
		return HX_INVALID_INSTRUCTION;
	}
}

hx_result_t hx_step(ec_context_t *context)
{
	if (context == NULL || context->program == NULL ||
	    (context->status != EC_STATUS_READY &&
	     context->status != EC_STATUS_RUNNING)) {
		return HX_NOT_RUNNABLE;
	}

	int count = cp_count(context->program);
	if (context->instruction_position == count) {
		context->status = EC_STATUS_FINISHED;
		return HX_PROGRAM_END;
	}
	if (context->instruction_position < 0 ||
	    context->instruction_position > count) {
		context->status = EC_STATUS_FAILED;
		return HX_INVALID_INSTRUCTION;
	}
	if (context->steps >= context->step_budget) {
		context->status = EC_STATUS_BUDGET_EXHAUSTED;
		return HX_BUDGET_EXHAUSTED;
	}

	context->steps++;
	int next_position = context->instruction_position + 1;
	hx_result_t result = execute_line(context, &next_position);
	if (result != HX_EXECUTED) {
		context->status = EC_STATUS_FAILED;
		return result;
	}
	context->instruction_position = next_position;
	context->status = EC_STATUS_RUNNING;
	return HX_EXECUTED;
}
