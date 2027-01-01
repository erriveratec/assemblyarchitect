#include <assert.h>
#include <stdlib.h>

#include "code_line_cl.h"
#include "gameplay/execution_context_ec.h"

static void free_line(code_line_t *line)
{
	if (line == NULL) {
		return;
	}
	free(line->ins);
	free(line->op1);
	free(line);
}

static code_line_t *new_line(int instruction)
{
	code_line_t *line = calloc(1, sizeof(*line));
	assert(line != NULL);
	line->ins = calloc(1, sizeof(*line->ins));
	assert(line->ins != NULL);
	line->ins->id = instruction;
	line->state = COMPLETE;
	return line;
}

static void test_isolated_context_lifecycle(void)
{
	code_program_t *program = cp_create(free_line);
	assert(program != NULL);
	code_line_t *label = new_line(LABEL);
	code_line_t *jump = new_line(JMP);
	jump->op1 = calloc(1, sizeof(*jump->op1));
	assert(jump->op1 != NULL);
	jump->op1->jptr = label;
	assert(cp_insert(program, 0, label) == CP_OK);
	assert(cp_insert(program, 1, jump) == CP_OK);

	int input[] = {4, 0, 7};
	ec_context_t first;
	ec_context_t second;
	assert(ec_init(&first, program, input, 3, 100) == EC_OK);
	assert(ec_init(&second, program, input, 3, 100) == EC_OK);
	assert(ec_init(&second, NULL, input, 3, 100) == EC_INVALID_ARGUMENT);
	assert(second.program == NULL);
	assert(ec_init(&second, program, input, EC_VALUE_CAPACITY + 1, 100) ==
	       EC_CAPACITY_EXCEEDED);
	assert(ec_init(&second, program, input, 3, 100) == EC_OK);

	/* State is independent between contexts and from the caller's input. */
	input[0] = 99;
	*ec_register_slot(&first, RBX) = 12;
	first.zero_flag = 1;
	first.input_position = 2;
	first.output[first.output_count++] = 5;
	first.instruction_position = 1;
	first.steps = 7;
	first.status = EC_STATUS_FAILED;
	assert(first.input[0] == 4);
	assert(*ec_register_slot(&second, RBX) == NO_VALUE);
	assert(second.zero_flag == NO_VALUE && second.output_count == 0);
	assert(ec_register_slot(&first, ZF) == NULL);

	ec_reset(&first);
	assert(*ec_register_slot(&first, RBX) == NO_VALUE);
	assert(first.zero_flag == NO_VALUE && first.input_position == 0);
	assert(first.output_count == 0 && first.instruction_position == 0);
	assert(first.steps == 0 && first.status == EC_STATUS_READY);
	assert(first.program == program && first.input_count == 3);
	assert(first.input[0] == 4 && first.step_budget == 100);

	ec_clear(&first);
	ec_clear(&second);
	assert(first.program == NULL && first.input_count == 0);

	/* The borrowed program is never modified. */
	assert(cp_count(program) == 2);
	assert(cp_get(program, 0) == label && cp_get(program, 1) == jump);
	assert(label->state == COMPLETE && jump->state == COMPLETE);
	assert(jump->op1->jptr == label);
	cp_destroy(program);
}

int main(void)
{
	test_isolated_context_lifecycle();
	return 0;
}
