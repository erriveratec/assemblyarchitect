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

static bool output_satisfied(const ec_context_t *context,
	const hx_goal_t *goal)
{
	return wc_values_satisfied(goal->expected, goal->expected_count,
		context->output, context->output_count,
		context->input_position >= goal->required_input_reads);
}

/* The visible engine evaluates this after every frame; only input reads
 * and output writes can change its result. */
static hx_result_t check_completion(const ec_context_t *context,
	const hx_goal_t *goal)
{
	if (goal == NULL) {
		return HX_EXECUTED;
	}
	switch (sm_completion_checkpoint(output_satisfied(context, goal),
		context->input_count - context->input_position,
		cp_count(context->program) <= goal->code_limit)) {
	case SM_COMPLETION_SUCCESS:
		return HX_COMPLETED;
	case SM_COMPLETION_EXCEEDS_CODE_LIMIT:
		return HX_EXCEEDS_CODE_LIMIT;
	default:
		return HX_EXECUTED;
	}
}

static hx_result_t finish_program(ec_context_t *context,
	const hx_goal_t *goal)
{
	sm_completion_t completion = goal == NULL ? SM_COMPLETION_PENDING :
		sm_program_end(output_satisfied(context, goal),
			context->output_count, goal->expected_count);
	switch (completion) {
	case SM_COMPLETION_SUCCESS:
		context->status = EC_STATUS_COMPLETED;
		return HX_COMPLETED;
	case SM_COMPLETION_OUTPUT_INCOMPLETE:
		context->status = EC_STATUS_FAILED;
		return HX_OUTPUT_INCOMPLETE;
	default:
		context->status = EC_STATUS_FINISHED;
		return HX_PROGRAM_END;
	}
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

static hx_result_t operate(ec_context_t *context, const code_line_t *line,
	const hx_goal_t *goal)
{
	if (!has_executable_operands(line)) {
		return HX_INVALID_OPERAND;
	}

	/* The source is read, and input consumed, before the destination is
	 * checked, matching the visible engine's operand order. */
	int source = 0;
	hx_result_t result = read_source(context, line->op2->id, &source);
	if (result == HX_EXECUTED && line->op2->id == IB) {
		/* Gameplay can complete once the input is read, before the
		 * instruction reaches its destination. */
		result = check_completion(context, goal);
	}
	if (result != HX_EXECUTED) {
		return result;
	}

	if (line->op1->id == OB) {
		if (context->output_count >= EC_VALUE_CAPACITY) {
			return HX_OUTPUT_FULL;
		}
		context->output[context->output_count++] = source;
		if (goal != NULL && !wc_values_match_prefix(goal->expected,
			goal->expected_count, context->output,
			context->output_count)) {
			return HX_INVALID_OUTPUT;
		}
		return check_completion(context, goal);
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

static hx_result_t execute_line(ec_context_t *context, const hx_goal_t *goal,
	int *next_position)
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
		return operate(context, line, goal);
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

wc_result_t hx_goal_init(hx_goal_t *goal, const wc_config_t *config,
	const int *input, int input_count, int code_limit)
{
	if (goal == NULL) {
		return WC_RESULT_INVALID_ARGUMENT;
	}
	*goal = (hx_goal_t){.code_limit = code_limit};
	wc_result_t result = wc_build_expected_values(config, input,
		input_count, goal->expected, EC_VALUE_CAPACITY,
		&goal->expected_count);
	if (result == WC_RESULT_OK) {
		result = wc_required_input_reads(config, input, input_count,
			&goal->required_input_reads);
	}
	return result;
}

hx_result_t hx_step(ec_context_t *context, const hx_goal_t *goal)
{
	if (context == NULL || context->program == NULL ||
	    (context->status != EC_STATUS_READY &&
	     context->status != EC_STATUS_RUNNING)) {
		return HX_NOT_RUNNABLE;
	}

	int count = cp_count(context->program);
	if (context->instruction_position == count) {
		return finish_program(context, goal);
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
	hx_result_t result = execute_line(context, goal, &next_position);
	if (result == HX_COMPLETED) {
		context->status = EC_STATUS_COMPLETED;
		return result;
	}
	if (result != HX_EXECUTED) {
		context->status = EC_STATUS_FAILED;
		return result;
	}
	context->instruction_position = next_position;
	context->status = EC_STATUS_RUNNING;
	return HX_EXECUTED;
}
