#ifndef WIN_CONDITION_WC_H
#define WIN_CONDITION_WC_H
#include <stdbool.h>

typedef enum wc_condition_t {
    WC_CONDITION_INVALID = 0,
    WC_CONDITION_TRANSFORMED_COPY,
    WC_CONDITION_GROUP_SUMS,
    WC_CONDITION_UNTIL_STOP,
    WC_CONDITION_COUNT_UNTIL_STOP,
    WC_CONDITION_DECREASING_OFFSET
} wc_condition_t;

typedef struct wc_config_t {
    wc_condition_t condition;

    int repetitions;
    int multiplier;
    int offset;
    bool reverse;

    int group_size;
    bool insert_between;
    int separator_value;

    bool filter_enabled;
    int target_value;
    int stop_value;

    int initial_offset;
} wc_config_t;

typedef enum wc_result_t {
    WC_RESULT_OK = 0,
    /* Missing pointers, empty input, or parameters invalid for the input. */
    WC_RESULT_INVALID_ARGUMENT,
    WC_RESULT_UNKNOWN_CONDITION,
    WC_RESULT_CAPACITY_EXCEEDED,
    /* count_until input has no stop value. */
    WC_RESULT_STOP_NOT_FOUND,
    WC_RESULT_OVERFLOW
} wc_result_t;

/*
 * Data-driven win-condition API. These functions neither read nor
 * modify gameplay buffers or the active condition; the gameplay API
 * below delegates to them.
 */
bool wc_parse_config(const char *text, wc_config_t *config);
wc_result_t wc_build_expected_values(const wc_config_t *config,
                                     const int *input, int input_count,
                                     int *expected, int capacity,
                                     int *expected_count);
wc_result_t wc_required_input_reads(const wc_config_t *config,
                                    const int *input, int input_count,
                                    int *required_reads);
bool wc_values_match_prefix(const int *expected, int expected_count,
                            const int *output, int output_count);
bool wc_values_satisfied(const int *expected, int expected_count,
                         const int *output, int output_count,
                         bool required_input_read);

/* Gameplay API operating on the input, output, and expected buffers. */
int wc_get_expected_output_size(void);
void wc_destroy_expected_output(void);
bool wc_create_expected_output(void);
bool wc_reset_expected_output(void);
void wc_print_expected_output(void);
bool wc_matches_expected_prefix(void);
bool wc_set_condition_from_text(const char *text);
bool wc_reset_condition(void);
bool wc_get_condition(wc_config_t *config);
bool wc_is_satisfied(void);
#endif
