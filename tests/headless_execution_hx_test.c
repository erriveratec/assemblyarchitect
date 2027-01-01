#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "code_line_cl.h"
#include "gameplay/headless_execution_hx.h"
#include "gameplay/validation_vd.h"

#define MAX_LINES 16

static void free_line(code_line_t *line)
{
	if (line == NULL) {
		return;
	}
	free(line->ins);
	free(line->op1);
	free(line->op2);
	free(line);
}

static operand_t *new_operand(int id)
{
	operand_t *operand = calloc(1, sizeof(*operand));
	assert(operand != NULL);
	operand->id = id;
	return operand;
}

static code_line_t *add_line(code_program_t *program, int instruction,
	int op1, int op2)
{
	code_line_t *line = calloc(1, sizeof(*line));
	assert(line != NULL);
	line->ins = calloc(1, sizeof(*line->ins));
	assert(line->ins != NULL);
	line->ins->id = instruction;
	line->state = COMPLETE;
	if (op1 != NO_OPERAND) {
		line->op1 = new_operand(op1);
	}
	if (op2 != NO_OPERAND) {
		line->op2 = new_operand(op2);
	}
	assert(cp_insert(program, cp_count(program), line) == CP_OK);
	return line;
}

static code_line_t *add_label(code_program_t *program, uint64_t identity)
{
	code_line_t *label = add_line(program, LABEL, NO_OPERAND, NO_OPERAND);
	label->label_identity = identity;
	return label;
}

static void add_jump(code_program_t *program, int instruction,
	uint64_t identity)
{
	code_line_t *jump = add_line(program, instruction, NO_OPERAND,
		NO_OPERAND);
	jump->op1 = new_operand(0);
	jump->op1->target_label_identity = identity;
}

static hx_result_t run(ec_context_t *context)
{
	hx_result_t result;
	while ((result = hx_step(context, NULL)) == HX_EXECUTED) {
	}
	return result;
}

/*
 * Reads input until a zero, writing each value minus one. Exercises MOV,
 * ADD, CMP, LABEL, JE taken/not taken, a backward JMP, IB and OB.
 */
static code_program_t *create_loop_program(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	add_label(program, 1);
	add_line(program, MOV, RAX, IB);
	add_line(program, CMP, RAX, IMMUP0);
	add_jump(program, JE, 2);
	add_line(program, MOV, RBX, RAX);
	add_line(program, ADD, RBX, IMMUP_1);
	add_line(program, MOV, OB, RBX);
	add_jump(program, JMP, 1);
	add_label(program, 2);
	return program;
}

static void test_loop_execution_and_program_immutability(void)
{
	code_program_t *program = create_loop_program();
	int count = cp_count(program);
	code_line_t *lines[MAX_LINES];
	int states[MAX_LINES];
	for (int i = 0; i < count; i++) {
		lines[i] = cp_get(program, i);
		states[i] = lines[i]->state;
	}

	int input[] = {3, 5, 0, 9};
	ec_context_t context;
	assert(ec_init(&context, program, input, 4, 100) == EC_OK);
	assert(run(&context) == HX_PROGRAM_END);
	assert(context.status == EC_STATUS_FINISHED);
	assert(context.output_count == 2);
	assert(context.output[0] == 2 && context.output[1] == 4);
	/* Logical termination leaves the remaining input unread. */
	assert(context.input_position == 3);
	assert(context.zero_flag == 1 && context.instruction_position == count);
	assert(hx_step(&context, NULL) == HX_NOT_RUNNABLE);

	/* Input runs out before the stop value: the step fails in place. */
	int short_input[] = {3};
	assert(ec_init(&context, program, short_input, 1, 100) == EC_OK);
	assert(run(&context) == HX_INPUT_EXHAUSTED);
	assert(context.status == EC_STATUS_FAILED);
	assert(context.instruction_position == 1 && context.output_count == 1);

	/* The budget bounds execution and counts only executed steps. */
	assert(ec_init(&context, program, input, 4, 5) == EC_OK);
	assert(run(&context) == HX_BUDGET_EXHAUSTED);
	assert(context.status == EC_STATUS_BUDGET_EXHAUSTED);
	assert(context.steps == 5 && context.instruction_position == 5);

	for (int i = 0; i < count; i++) {
		assert(cp_get(program, i) == lines[i]);
		assert((int)lines[i]->state == states[i]);
	}
	assert(lines[3]->op1->target_label_identity == 2);
	assert(lines[7]->op1->target_label_identity == 1);
	assert(lines[3]->op1->jptr == NULL && lines[7]->op1->jptr == NULL);
	ec_clear(&context);
	cp_destroy(program);
}

static hx_result_t run_single(int instruction, int op1, int op2)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	if (instruction == JE || instruction == JMP) {
		add_jump(program, instruction, op1);
	} else {
		add_line(program, instruction, op1, op2);
	}
	ec_context_t context;
	assert(ec_init(&context, program, NULL, 0, 10) == EC_OK);
	hx_result_t result = hx_step(&context, NULL);
	assert(context.status == EC_STATUS_FAILED);
	assert(context.instruction_position == 0);
	ec_clear(&context);
	cp_destroy(program);
	return result;
}

static void test_invalid_execution(void)
{
	assert(run_single(ADD, RCX, IMMUP1) == HX_UNINITIALIZED_REGISTER);
	assert(run_single(MOV, RAX, RDX) == HX_UNINITIALIZED_REGISTER);
	assert(run_single(JE, 1, NO_OPERAND) == HX_INVALID_FLAG);
	assert(run_single(JMP, 7, NO_OPERAND) == HX_INVALID_JUMP_TARGET);
	assert(run_single(ADD, OB, RAX) == HX_INVALID_OPERAND);
	assert(run_single(MOV, RAX, IMMDO1) == HX_INVALID_OPERAND);
	assert(hx_step(NULL, NULL) == HX_NOT_RUNNABLE);
}

/*
 * Gameplay checks completion once input is read, before the instruction
 * reaches its destination, so the read that satisfies a stop-based goal
 * completes even though this CMP would fault on its unset register.
 */
static void test_goal_completes_at_input_read(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	add_line(program, CMP, RCX, IB);
	wc_config_t config = {
		.condition = WC_CONDITION_UNTIL_STOP,
		.stop_value = 0
	};
	int input[] = {0};
	hx_goal_t goal;
	assert(hx_goal_init(&goal, &config, input, 1, 1) == WC_RESULT_OK);
	assert(goal.expected_count == 0 && goal.required_input_reads == 1);

	ec_context_t context;
	assert(ec_init(&context, program, input, 1, 10) == EC_OK);
	assert(hx_step(&context, &goal) == HX_COMPLETED);
	assert(context.status == EC_STATUS_COMPLETED);
	assert(context.input_position == 1 && context.instruction_position == 0);
	assert(hx_step(&context, &goal) == HX_NOT_RUNNABLE);

	assert(ec_init(&context, program, input, 1, 10) == EC_OK);
	assert(hx_step(&context, NULL) == HX_UNINITIALIZED_REGISTER);
	ec_clear(&context);
	cp_destroy(program);
}

/* Stop-based input like level 13: ten values with one forced zero. */
static vd_request_t stop_request(const code_program_t *program)
{
	return (vd_request_t){
		.program = program,
		.input = {.type = NATURAL, .size = 10, .mod = FORCE},
		.condition = {.condition = WC_CONDITION_UNTIL_STOP},
		.code_limit = 99,
		.case_count = VD_DEFAULT_CASE_COUNT,
		.seed = 7
	};
}

static vd_status_t validate(vd_session_t *session,
	const vd_request_t *request, int step_quota)
{
	vd_status_t status = vd_begin(session, request);
	while (status == VD_RUNNING) {
		status = vd_advance(session, step_quota);
	}
	return status;
}

/* Copies input until the stop value. */
static code_program_t *create_copy_program(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	add_label(program, 1);
	add_line(program, MOV, RAX, IB);
	add_line(program, CMP, RAX, IMMUP0);
	add_jump(program, JE, 2);
	add_line(program, MOV, OB, RAX);
	add_jump(program, JMP, 1);
	add_label(program, 2);
	return program;
}

static void test_validation_passes_correct_program(void)
{
	code_program_t *program = create_copy_program();
	int count = cp_count(program);
	code_line_t *lines[MAX_LINES];
	int states[MAX_LINES];
	for (int i = 0; i < count; i++) {
		lines[i] = cp_get(program, i);
		states[i] = lines[i]->state;
	}
	srand(42);
	int expected_rand = rand();
	srand(42);

	vd_request_t request = stop_request(program);
	vd_session_t session;
	assert(validate(&session, &request, 1000000) == VD_PASSED);
	assert(session.cases_passed == VD_DEFAULT_CASE_COUNT);
	/* Incremental advancing reaches the same result. */
	assert(validate(&session, &request, 1) == VD_PASSED);
	assert(session.cases_passed == VD_DEFAULT_CASE_COUNT);

	/* Gameplay's random sequence and the program are untouched. */
	assert(rand() == expected_rand);
	for (int i = 0; i < count; i++) {
		assert(cp_get(program, i) == lines[i]);
		assert((int)lines[i]->state == states[i]);
	}
	cp_destroy(program);
}

/*
 * Copies exactly three values, which is only correct when the stop value
 * is fourth; validation must find a valid input where it is not.
 */
static void test_validation_reports_first_counterexample(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	for (int i = 0; i < 3; i++) {
		add_line(program, MOV, RAX, IB);
		add_line(program, MOV, OB, RAX);
	}
	add_line(program, MOV, RAX, IB);

	vd_request_t request = stop_request(program);
	vd_session_t session;
	assert(validate(&session, &request, 1000000) == VD_COUNTEREXAMPLE);
	vd_counterexample_t found = session.counterexample;
	assert(session.cases_passed == found.case_index);
	assert(found.case_index > 0);
	assert(found.reason == HX_OUTPUT_INCOMPLETE);
	assert(found.input_count == 10 && found.input[3] != 0);
	int zeros = 0;
	for (int i = 0; i < found.input_count; i++) {
		zeros += found.input[i] == 0;
		assert(found.input[i] >= 0 && found.input[i] <= 9);
	}
	assert(zeros == 1);

	/* The same request reproduces the counterexample... */
	assert(validate(&session, &request, 7) == VD_COUNTEREXAMPLE);
	assert(memcmp(&session.counterexample, &found, sizeof(found)) == 0);

	/* ...and replaying its input alone fails the same way. */
	hx_goal_t goal;
	assert(hx_goal_init(&goal, &request.condition, found.input,
		found.input_count, request.code_limit) == WC_RESULT_OK);
	ec_context_t context;
	assert(ec_init(&context, program, found.input, found.input_count,
		100) == EC_OK);
	hx_result_t result;
	while ((result = hx_step(&context, &goal)) == HX_EXECUTED) {
	}
	assert(result == found.reason);
	ec_clear(&context);
	cp_destroy(program);
}

static void test_validation_bounds_infinite_loop(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	add_label(program, 1);
	add_jump(program, JMP, 1);

	vd_request_t request = stop_request(program);
	vd_session_t session;
	assert(validate(&session, &request, 1000000) == VD_COUNTEREXAMPLE);
	assert(session.counterexample.case_index == 0);
	assert(session.counterexample.reason == HX_BUDGET_EXHAUSTED);

	request.case_count = 0;
	assert(vd_begin(&session, &request) == VD_UNAVAILABLE);
	cp_destroy(program);
}

int main(void)
{
	test_loop_execution_and_program_immutability();
	test_invalid_execution();
	test_goal_completes_at_input_read();
	test_validation_passes_correct_program();
	test_validation_reports_first_counterexample();
	test_validation_bounds_infinite_loop();
	return 0;
}
