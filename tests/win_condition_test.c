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

/*
 * Activates a condition through the gameplay API and builds the same
 * condition from plain values, then checks both accept the built
 * output and reject it once its last value changes.
 */
static void assert_gameplay_parity(const char *text, const int *input,
								   int input_count, int *expected,
								   int *expected_count)
{
	wc_config_t config;
	bf_create_input_list();
	bf_create_output_list();
	append_test_values(get_input_list(), input, input_count);
	assert(wc_set_condition_from_text(text));
	assert(wc_parse_config(text, &config));
	assert(wc_build_expected_values(&config, input, input_count, expected,
									16, expected_count) == WC_RESULT_OK);
	assert(*expected_count > 0);
	assert(wc_get_expected_output_size() == *expected_count);

	append_test_values(bf_get_output_list(), expected, *expected_count);
	assert(wc_matches_expected_prefix() && wc_is_satisfied());
	assert(wc_values_match_prefix(expected, *expected_count, expected,
								  *expected_count));
	assert(wc_values_satisfied(expected, *expected_count, expected,
							   *expected_count, false));

	int changed[16];
	for (int index = 0; index < *expected_count; index++) {
		changed[index] = expected[index];
	}
	changed[*expected_count - 1]++;
	vb_value_box_t *last = List_last(bf_get_output_list());
	last->value++;
	assert(!wc_matches_expected_prefix() && !wc_is_satisfied());
	assert(!wc_values_match_prefix(expected, *expected_count, changed,
								   *expected_count));
	assert(!wc_values_satisfied(expected, *expected_count, changed,
								*expected_count, true));

	bf_destroy_buffer_lists();
	wc_destroy_expected_output();
}

static void test_data_driven_parity(void)
{
	int expected[16];
	int count = 0;

	const int transform_input[] = {1, 2, 4};
	assert_gameplay_parity("WIN1 2 3 1 true", transform_input, 3, expected,
						   &count);
	const int reversed_copies[] = {13, 13, 7, 7, 4, 4};
	assert(count == 6);
	for (int index = 0; index < count; index++) {
		assert(expected[index] == reversed_copies[index]);
	}

	const int group_input[] = {1, 2, 3, 4};
	assert_gameplay_parity("WIN2 2 true 0", group_input, 4, expected, &count);
	const int filter_input[] = {7, 2, 7, 0, 7};
	assert_gameplay_parity("WIN3 1 7 0", filter_input, 5, expected, &count);
	const int count_input[] = {3, 2, 3, 0, 3};
	assert_gameplay_parity("WIN4 3 0", count_input, 5, expected, &count);
	const int offset_input[] = {1, 2, 3};
	assert_gameplay_parity("WIN5 10", offset_input, 3, expected, &count);

	/* Empty expected output requires reading through the stop value. */
	wc_config_t config;
	int required_reads = 0;
	const int empty_before_stop[] = {2, 4, 0, 7};
	assert(wc_parse_config("WIN3 1 7 0", &config));
	assert(wc_build_expected_values(&config, empty_before_stop, 4, expected,
									16, &count) == WC_RESULT_OK &&
		   count == 0);
	assert(wc_required_input_reads(&config, empty_before_stop, 4,
								   &required_reads) == WC_RESULT_OK &&
		   required_reads == 3);
	assert(wc_values_match_prefix(expected, 0, NULL, 0));
	assert(!wc_values_satisfied(expected, 0, NULL, 0, 2 >= required_reads));
	assert(wc_values_satisfied(expected, 0, NULL, 0, 3 >= required_reads));
	assert(!wc_values_match_prefix(expected, 0, empty_before_stop, 1));

	/* Gameplay and data-driven builders both reject a missing stop. */
	const int missing_stop[] = {3, 2};
	bf_create_input_list();
	bf_create_output_list();
	append_test_values(get_input_list(), missing_stop, 2);
	assert(!wc_set_condition_from_text("WIN4 3 0"));
	assert(wc_parse_config("WIN4 3 0", &config));
	assert(wc_build_expected_values(&config, missing_stop, 2, expected, 16,
									&count) == WC_RESULT_STOP_NOT_FOUND &&
		   count == 0);
	bf_destroy_buffer_lists();

	assert(wc_parse_config("WIN5 10", &config));
	assert(wc_build_expected_values(&config, offset_input, 3, expected, 2,
									&count) == WC_RESULT_CAPACITY_EXCEEDED);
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
	test_data_driven_parity();
	return 0;
}
