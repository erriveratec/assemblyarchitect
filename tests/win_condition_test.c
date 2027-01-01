#include <assert.h>
#include <stdlib.h>

#include "buffers_bf.h"
#include "gameplay/win_condition_wc.h"

static void append_test_values(List *list, const int *values, int count)
{
	assert(list != NULL && values != NULL && count >= 0);
	for (int index = 0; index < count; index++) {
		vb_value_box_t *value = calloc(1, sizeof(*value));
		assert(value != NULL);
		value->value = values[index];
		value->type = 1;
		List_push(list, value);
	}
}

static void read_input_value(void)
{
	vb_value_box_t *value = List_shift(get_input_list());
	assert(value != NULL);
	free(value);
}

static void assert_complete_output(const int *values, int count)
{
	append_test_values(bf_get_output_list(), values, count);
	assert(wc_get_expected_output_size() == count);
	assert(wc_is_satisfied());
}

static void test_level_win_condition_semantics(void)
{
	assert(get_input_list() == NULL && bf_get_output_list() == NULL);
	bf_create_input_list();
	bf_create_output_list();
	const int pair_inputs[] = {1, 2, 3, 4, 5, 6};
	append_test_values(get_input_list(), pair_inputs, 6);

	assert(wc_set_condition_from_text("WIN2 2 false 0"));
	assert(wc_get_expected_output_size() == 3);
	const int pair_sums[] = {3, 7, 11};
	assert_complete_output(pair_sums, 3);

	bf_reset_output_list();
	assert(wc_set_condition_from_text("WIN2 2 true 0"));
	assert(wc_get_expected_output_size() == 5);
	const int interleaved_sums[] = {3, 0, 7, 0, 11};
	assert_complete_output(interleaved_sums, 5);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	int offset_inputs[10] = {0};
	append_test_values(get_input_list(), offset_inputs, 10);
	assert(wc_set_condition_from_text("WIN5 10"));
	const int decreasing_offsets[] = {10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
	assert_complete_output(decreasing_offsets, 10);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();

	bf_create_input_list();
	bf_create_output_list();
	const int filtered_inputs[] = {7, 2, 7, 0, 7, 7};
	append_test_values(get_input_list(), filtered_inputs, 6);
	assert(wc_set_condition_from_text("WIN3 1 7 0"));
	const int filtered_output[] = {7, 7};
	assert_complete_output(filtered_output, 2);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int no_matches_before_stop[] = {2, 4, 0, 7};
	append_test_values(get_input_list(), no_matches_before_stop, 4);
	assert(wc_set_condition_from_text("WIN3 1 7 0"));
	assert(wc_get_expected_output_size() == 0);
	assert(wc_matches_expected_prefix());
	/* Empty output cannot complete before the stop value is read. */
	assert(!wc_is_satisfied());
	read_input_value();
	read_input_value();
	assert(wc_matches_expected_prefix() && !wc_is_satisfied());
	read_input_value();
	assert(wc_matches_expected_prefix() && wc_is_satisfied());
	const int unexpected_output[] = {2};
	append_test_values(bf_get_output_list(), unexpected_output, 1);
	assert(!wc_matches_expected_prefix() && !wc_is_satisfied());

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int no_stop_value[] = {2, 4};
	append_test_values(get_input_list(), no_stop_value, 2);
	assert(wc_set_condition_from_text("WIN3 1 7 0"));
	assert(wc_get_expected_output_size() == 0);
	/* Exhausting input does not substitute for reading the stop value. */
	read_input_value();
	read_input_value();
	assert(wc_matches_expected_prefix() && !wc_is_satisfied());

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int counted_inputs[] = {3, 2, 3, 0, 3};
	append_test_values(get_input_list(), counted_inputs, 5);
	assert(wc_set_condition_from_text("WIN4 3 0"));
	const int counted_output[] = {2};
	assert_complete_output(counted_output, 1);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
	bf_create_input_list();
	bf_create_output_list();
	const int no_matches_to_count[] = {2, 4, 0, 3};
	append_test_values(get_input_list(), no_matches_to_count, 4);
	assert(wc_set_condition_from_text("WIN4 3 0"));
	const int zero_count[] = {0};
	assert_complete_output(zero_count, 1);

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
}

int main(void)
{
	test_level_win_condition_semantics();
	return 0;
}
