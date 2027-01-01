#include <assert.h>
#include "arrow_ar.h"
#include "code_window_cw.h"
#include "control_flow_cf.h"
#include "registers_rg.h"

static const code_program_t *test_code_program(void);
static bool test_move_execution_arrow(int line_pos);
static vb_value_box_t test_get_flag(int id);
static cf_result_t count_jump_execution(const code_program_t *program,
	code_line_t *jump);
static vb_value_box_t test_get_register(int id);
static int test_get_register_x(int id);
static int test_get_register_y(int id);
static vb_value_box_t test_get_empty_ibox(void);
static void test_set_flag(int id, vb_value_box_t val);

#define cw_get_code_program test_code_program
#define ar_move_execution_arrow test_move_execution_arrow
#define rg_get_flag_value_box_by_id test_get_flag
#define cf_apply_jump_execution count_jump_execution
#define rg_get_register_value_box_by_id test_get_register
#define rg_get_register_value_box_x_coord_by_id test_get_register_x
#define rg_get_register_value_box_y_coord_by_id test_get_register_y
#define rg_get_ibox_value_box test_get_empty_ibox
#define rg_set_flag_value_box test_set_flag
#include "../source/game_mechanics_mc.c"
#undef rg_set_flag_value_box
#undef rg_get_ibox_value_box
#undef rg_get_register_value_box_y_coord_by_id
#undef rg_get_register_value_box_x_coord_by_id
#undef rg_get_register_value_box_by_id
#undef cf_apply_jump_execution
#undef rg_get_flag_value_box_by_id
#undef ar_move_execution_arrow
#undef cw_get_code_program

static code_program_t *program;
static bool arrow_in_place;
static int arrow_line;
static int flag_value;
static int flag_accesses;
static int jumps_applied;
static int register_value;
static int zf_written;

static const code_program_t *test_code_program(void)
{
	return program;
}

static bool test_move_execution_arrow(int line_pos)
{
	arrow_line = line_pos;
	return arrow_in_place;
}

static vb_value_box_t test_get_flag(int id)
{
	assert(id == ZF);
	flag_accesses++;
	return (vb_value_box_t){.box = {240, 180, vb_get_size().w, vb_get_size().h},
		.value = flag_value};
}

static cf_result_t count_jump_execution(const code_program_t *active_program,
	code_line_t *jump)
{
	jumps_applied++;
	return cf_apply_jump_execution(active_program, jump);
}

static vb_value_box_t test_get_register(int id)
{
	assert(id == RBX);
	return (vb_value_box_t){.box = {40, 120, vb_get_size().w, vb_get_size().h},
		.value = register_value};
}

static int test_get_register_x(int id)
{
	return test_get_register(id).box.x;
}

static int test_get_register_y(int id)
{
	return test_get_register(id).box.y;
}

static vb_value_box_t test_get_empty_ibox(void)
{
	return (vb_value_box_t){.value = NO_VALUE};
}

static void test_set_flag(int id, vb_value_box_t val)
{
	assert(id == ZF);
	zf_written = val.value;
}

static void release_fixture_line(code_line_t *line)
{
	(void)line;
}

static void check_commit(int instruction, int zf, bool taken, bool delayed)
{
	instruction_t jump_instruction = {.id = instruction};
	instruction_t label_instruction = {.id = LABEL};
	code_line_t target = {.ins = &label_instruction, .state = COMPLETE,
		.label_identity = 1};
	code_line_t fallthrough = {.ins = &label_instruction, .state = COMPLETE,
		.label_identity = 2};
	operand_t destination = {.id = 2, .jptr = &target, .target_label_identity = 1};
	code_line_t jump = {.ins = &jump_instruction, .op1 = &destination,
		.state = COMPLETE};
	program = cp_create(release_fixture_line);
	assert(program != NULL);
	assert(cp_insert(program, 0, &jump) == CP_OK);
	assert(cp_insert(program, 1, &fallthrough) == CP_OK);
	assert(cp_insert(program, 2, &target) == CP_OK);
	mc_reset_avatar();

	flag_value = zf;
	flag_accesses = 0;
	jumps_applied = 0;
	arrow_in_place = !delayed;
	for (int frame = 0; frame < 1000 && jump.state != EXECUTED &&
	     !g_ravatar.op1_retrieved; frame++) {
		execute_instruction(&jump, 0);
	}
	assert(flag_accesses > 0);
	const int accesses_after_retrieval = flag_accesses;
	if (delayed) {
		assert(g_ravatar.op1_retrieved);
		assert(g_ravatar.op_delivered);
		assert(g_ravatar.mainval.value == zf);
		flag_value = 1 - zf;
		for (int frame = 0; frame < 4; frame++) {
			execute_instruction(&jump, 0);
			assert(jump.state == IN_EXECUTION);
			assert(jumps_applied == 0);
		}
		arrow_in_place = true;
		execute_instruction(&jump, 0);
	}
	assert(jump.state == EXECUTED);
	assert(fallthrough.state == (taken ? EXECUTED : COMPLETE));
	assert(target.state == COMPLETE);
	assert(!g_ravatar.op1_retrieved && !g_ravatar.op2_retrieved &&
	       !g_ravatar.op_delivered);
	assert(mc_get_operation_flag() == NO_OPERATION);

	arrow_in_place = false;
	mc_run_code();
	assert(arrow_line == (taken ? 2 : 1));
	assert(jumps_applied == (taken ? 1 : 0));
	assert(flag_accesses == accesses_after_retrieval);
	cp_destroy(program);
}

static void check_cmp_flag(int reg, int src, bool delayed)
{
	instruction_t cmp_instruction = {.id = CMP};
	operand_t destination = {.id = RBX};
	operand_t source = {.id = IMM_MIN + 1};
	code_line_t cmp = {.ins = &cmp_instruction, .op1 = &destination,
		.op2 = &source, .state = COMPLETE};
	mc_reset_avatar();
	g_ravatar.mainval.value = src;
	g_ravatar.op2_retrieved = true;
	register_value = reg;
	zf_written = NO_VALUE;
	arrow_in_place = !delayed;

	int frame = 0;
	for (; delayed && frame < 1000; frame++) {
		execute_instruction(&cmp, 0);
		assert(cmp.state == IN_EXECUTION);
		assert(zf_written == NO_VALUE);
	}
	arrow_in_place = true;
	for (frame = 0; frame < 1000 && cmp.state != EXECUTED; frame++) {
		execute_instruction(&cmp, 0);
	}
	assert(cmp.state == EXECUTED);
	assert(zf_written == (reg - src == 0 ? 1 : 0));
	assert(mc_get_operation_flag() != REG_VALUE_INVALID &&
	       mc_get_operation_flag() != FLAG_VALUE_INVALID);
	mc_set_operation_flag(NO_OPERATION);
}

static void check_pure_semantics(void)
{
	int result = 5;
	assert(sm_add(3, -4, &result) && result == -1);
	assert(!sm_add(NO_VALUE, 2, &result) && result == -1);
	assert(!sm_compare(NO_VALUE, 2, &result) && result == -1);
	assert(sm_conditional_jump(JE, NO_VALUE) == SM_BRANCH_UNDECIDED);
	assert(sm_conditional_jump(JNE, NO_VALUE) == SM_BRANCH_UNDECIDED);
}

int main(void)
{
	check_pure_semantics();
	bf_create_input_list();
	bf_create_output_list();
	assert(wc_create_expected_output());
	for (int fast = 0; fast <= 1; fast++) {
		ax_set_fast_move_delta(fast != 0);
		for (int delayed = 0; delayed <= 1; delayed++) {
			check_commit(JE, 1, true, delayed != 0);
			check_commit(JE, 0, false, delayed != 0);
			check_commit(JNE, 0, true, delayed != 0);
			check_commit(JNE, 1, false, delayed != 0);
			check_cmp_flag(3, 3, delayed != 0);
			check_cmp_flag(6, 0, delayed != 0);
		}
	}
	mc_destroy_avatar_textures();
	wc_destroy_expected_output();
	bf_destroy_buffer_lists();
	return 0;
}
