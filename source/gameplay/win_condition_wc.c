#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include "list.h"
#include "win_condition_wc.h"
#include "ui/value_box_vb.h"
#include "aux.h"
#include "buffers_bf.h"


//Strings for the win condition
#define STR_WIN1 "WIN1"
#define STR_WIN2 "WIN2"
#define STR_WIN3 "WIN3"
#define STR_WIN4 "WIN4"
#define STR_WIN5 "WIN5"

#define WIN_CONDITION_LENGTH 128

static List *g_expected_output = NULL;

static wc_config_t g_active_config = {
    .condition = WC_CONDITION_INVALID
};

static bool g_has_active_config = false;

/*
 * Input size when the expected output was built, and the number of
 * input values that must be read before an empty expected output
 * can be satisfied.
 */
static int g_built_input_count = 0;
static int g_required_input_reads = 0;

/*
 * Destination for generated expected values. `sources` is optional;
 * when present it receives the input index whose type each expected
 * value inherits in gameplay.
 */
typedef struct wc_value_writer_t {
    int *values;
    int *sources;
    int capacity;
    int count;
} wc_value_writer_t;



#define WC_TOKEN_DELIMITERS " \t\r\n"

static void wc_invalidate_active_condition(void)
{
    g_active_config = (wc_config_t) {
        .condition = WC_CONDITION_INVALID
    };

    g_has_active_config = false;
}

static bool wc_next_int(char **saveptr, int *result)
{
    assert(saveptr != NULL);
    assert(result != NULL);

    char *token = strtok_r(
        NULL,
        WC_TOKEN_DELIMITERS,
        saveptr
    );

    if (token == NULL) {
        return false;
    }

    errno = 0;

    char *end = NULL;
    long value = strtol(token, &end, 10);

    if (errno != 0 ||
        end == token ||
        *end != '\0' ||
        value < INT_MIN ||
        value > INT_MAX) {
        return false;
    }

    *result = (int)value;
    return true;
}

static bool wc_next_bool(char **saveptr, bool *result)
{
    assert(saveptr != NULL);
    assert(result != NULL);

    char *token = strtok_r(
        NULL,
        WC_TOKEN_DELIMITERS,
        saveptr
    );

    if (token == NULL) {
        return false;
    }

    if (strcmp(token, "true") == 0) {
        *result = true;
        return true;
    }

    if (strcmp(token, "false") == 0) {
        *result = false;
        return true;
    }

    return false;
}

static bool wc_parse_condition(
    const char *text,
    wc_config_t *config
)
{
    assert(text != NULL);
    assert(config != NULL);

    size_t text_length = strlen(text);

    if (text_length >= WIN_CONDITION_LENGTH) {
        return false;
    }

    char buffer[WIN_CONDITION_LENGTH];
    memcpy(buffer, text, text_length + 1);

    *config = (wc_config_t) {
        .condition = WC_CONDITION_INVALID
    };

    char *saveptr = NULL;

    char *condition = strtok_r(
        buffer,
        WC_TOKEN_DELIMITERS,
        &saveptr
    );

    if (condition == NULL) {
        return false;
    }

    if (strcmp(condition, STR_WIN1) == 0) {
        config->condition =
            WC_CONDITION_TRANSFORMED_COPY;

        return
            wc_next_int(
                &saveptr,
                &config->repetitions
            ) &&
            wc_next_int(
                &saveptr,
                &config->multiplier
            ) &&
            wc_next_int(
                &saveptr,
                &config->offset
            ) &&
            wc_next_bool(
                &saveptr,
                &config->reverse
            );
    }

    if (strcmp(condition, STR_WIN2) == 0) {
        config->condition =
            WC_CONDITION_GROUP_SUMS;

        return
            wc_next_int(
                &saveptr,
                &config->group_size
            ) &&
            wc_next_bool(
                &saveptr,
                &config->insert_between
            ) &&
            wc_next_int(
                &saveptr,
                &config->separator_value
            );
    }

    if (strcmp(condition, STR_WIN3) == 0) {
        config->condition =
            WC_CONDITION_UNTIL_STOP;

        int filter = 0;

        bool valid =
            wc_next_int(&saveptr, &filter) &&
            wc_next_int(
                &saveptr,
                &config->target_value
            ) &&
            wc_next_int(
                &saveptr,
                &config->stop_value
            );

        if (!valid || (filter != 0 && filter != 1)) {
            return false;
        }

        config->filter_enabled = filter == 1;
        return true;
    }

    if (strcmp(condition, STR_WIN4) == 0) {
        config->condition =
            WC_CONDITION_COUNT_UNTIL_STOP;

        return
            wc_next_int(
                &saveptr,
                &config->target_value
            ) &&
            wc_next_int(
                &saveptr,
                &config->stop_value
            );
    }

    if (strcmp(condition, STR_WIN5) == 0) {
        config->condition =
            WC_CONDITION_DECREASING_OFFSET;

        return wc_next_int(
            &saveptr,
            &config->initial_offset
        );
    }

    return false;
}


/*
 * Parses a win-condition definition without activating it.
 *
 * Returns false when text or config is NULL or the text is invalid.
 */
bool wc_parse_config(const char *text, wc_config_t *config)
{
    if (text == NULL || config == NULL) {
        return false;
    }

    return wc_parse_condition(text, config);
}

static wc_result_t wc_write_value(
    wc_value_writer_t *writer,
    long long value,
    int source
)
{
    if (value < INT_MIN || value > INT_MAX) {
        return WC_RESULT_OVERFLOW;
    }

    if (writer->count >= writer->capacity) {
        return WC_RESULT_CAPACITY_EXCEEDED;
    }

    writer->values[writer->count] = (int)value;

    if (writer->sources != NULL) {
        writer->sources[writer->count] = source;
    }

    ++writer->count;
    return WC_RESULT_OK;
}

/*
 * Copies every input value transformed as
 *
 *     multiplier * input_value + offset
 *
 * `repetitions` times. When `reverse` is true, the resulting
 * sequence is reversed.
 */
static wc_result_t wc_build_transformed_copy(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    if (config->repetitions <= 0 || config->multiplier <= 0) {
        return WC_RESULT_INVALID_ARGUMENT;
    }

    for (int index = 0; index < input_count; ++index) {
        long long transformed_value =
            (long long)config->multiplier * input[index] +
            config->offset;

        for (int i = 0; i < config->repetitions; ++i) {
            wc_result_t result = wc_write_value(
                writer,
                transformed_value,
                index
            );

            if (result != WC_RESULT_OK) {
                return result;
            }
        }
    }

    if (!config->reverse) {
        return WC_RESULT_OK;
    }

    for (int low = 0, high = writer->count - 1; low < high;
         ++low, --high) {
        int value = writer->values[low];
        writer->values[low] = writer->values[high];
        writer->values[high] = value;

        if (writer->sources != NULL) {
            int source = writer->sources[low];
            writer->sources[low] = writer->sources[high];
            writer->sources[high] = source;
        }
    }

    return WC_RESULT_OK;
}

/*
 * Sums input values in fixed-size groups. When insert_between is
 * true, separator_value is inserted between consecutive group sums.
 * Both inherit the type of the group's last input value.
 */
static wc_result_t wc_build_group_sums(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    if (config->group_size <= 0 ||
        input_count % config->group_size != 0) {
        return WC_RESULT_INVALID_ARGUMENT;
    }

    long long group_sum = 0;

    for (int index = 0; index < input_count; ++index) {
        group_sum += input[index];

        int value_count = index + 1;

        if (value_count % config->group_size != 0) {
            continue;
        }

        wc_result_t result = wc_write_value(
            writer,
            group_sum,
            index
        );

        if (result == WC_RESULT_OK &&
            config->insert_between &&
            value_count < input_count) {
            result = wc_write_value(
                writer,
                config->separator_value,
                index
            );
        }

        if (result != WC_RESULT_OK) {
            return result;
        }

        group_sum = 0;
    }

    return WC_RESULT_OK;
}

/*
 * Copies input values encountered before the stop value. When
 * filter_enabled is true, only values matching target_value are
 * copied. The stop value itself is not copied, and input without a
 * stop value is copied completely.
 */
static wc_result_t wc_build_until_stop(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    for (int index = 0; index < input_count; ++index) {
        if (input[index] == config->stop_value) {
            break;
        }

        if (config->filter_enabled &&
            input[index] != config->target_value) {
            continue;
        }

        wc_result_t result = wc_write_value(
            writer,
            input[index],
            index
        );

        if (result != WC_RESULT_OK) {
            return result;
        }
    }

    return WC_RESULT_OK;
}

/*
 * Counts occurrences of target_value before stop_value. The count
 * inherits the type of the stop element.
 */
static wc_result_t wc_build_count_until_stop(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    int count = 0;

    for (int index = 0; index < input_count; ++index) {
        /*
         * Stop takes precedence if target_value and stop_value
         * happen to contain the same value.
         */
        if (input[index] == config->stop_value) {
            return wc_write_value(writer, count, index);
        }

        if (input[index] == config->target_value) {
            ++count;
        }
    }

    return WC_RESULT_STOP_NOT_FOUND;
}

/*
 * Adds a decreasing offset to each input value. The first value
 * receives initial_offset, and the offset decreases by one for every
 * following value.
 */
static wc_result_t wc_build_decreasing_offset(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    for (int index = 0; index < input_count; ++index) {
        long long offset =
            (long long)config->initial_offset - index;

        wc_result_t result = wc_write_value(
            writer,
            input[index] + offset,
            index
        );

        if (result != WC_RESULT_OK) {
            return result;
        }
    }

    return WC_RESULT_OK;
}

static wc_result_t wc_build_values(
    const wc_config_t *config,
    const int *input,
    int input_count,
    wc_value_writer_t *writer
)
{
    if (config == NULL || input == NULL || input_count <= 0 ||
        writer->capacity < 0 ||
        (writer->values == NULL && writer->capacity > 0)) {
        return WC_RESULT_INVALID_ARGUMENT;
    }

    switch (config->condition) {
        case WC_CONDITION_TRANSFORMED_COPY:
            return wc_build_transformed_copy(
                config, input, input_count, writer);

        case WC_CONDITION_GROUP_SUMS:
            return wc_build_group_sums(
                config, input, input_count, writer);

        case WC_CONDITION_UNTIL_STOP:
            return wc_build_until_stop(
                config, input, input_count, writer);

        case WC_CONDITION_COUNT_UNTIL_STOP:
            return wc_build_count_until_stop(
                config, input, input_count, writer);

        case WC_CONDITION_DECREASING_OFFSET:
            return wc_build_decreasing_offset(
                config, input, input_count, writer);

        case WC_CONDITION_INVALID:
        default:
            return WC_RESULT_UNKNOWN_CONDITION;
    }
}

/*
 * Builds the expected output for `input` into caller-owned storage.
 *
 * On success, *expected_count receives the number of values written.
 * On failure, *expected_count is zero and the contents of `expected`
 * are unspecified.
 */
wc_result_t wc_build_expected_values(
    const wc_config_t *config,
    const int *input,
    int input_count,
    int *expected,
    int capacity,
    int *expected_count
)
{
    if (expected_count == NULL) {
        return WC_RESULT_INVALID_ARGUMENT;
    }

    wc_value_writer_t writer = {
        .values = expected,
        .sources = NULL,
        .capacity = capacity,
        .count = 0
    };

    wc_result_t result =
        wc_build_values(config, input, input_count, &writer);

    *expected_count = result == WC_RESULT_OK ? writer.count : 0;
    return result;
}

/*
 * Computes the input reads required before an empty expected output
 * can be satisfied. Stop-based conditions require reading through
 * the stop value; when it is absent, the requirement exceeds the
 * input size so exhausting input cannot substitute. Other conditions
 * require at least one read.
 */
wc_result_t wc_required_input_reads(
    const wc_config_t *config,
    const int *input,
    int input_count,
    int *required_reads
)
{
    if (config == NULL || required_reads == NULL ||
        input_count < 0 || input_count == INT_MAX ||
        (input == NULL && input_count > 0)) {
        return WC_RESULT_INVALID_ARGUMENT;
    }

    *required_reads = 1;

    if (config->condition != WC_CONDITION_UNTIL_STOP &&
        config->condition != WC_CONDITION_COUNT_UNTIL_STOP) {
        return WC_RESULT_OK;
    }

    *required_reads = input_count + 1;

    for (int index = 0; index < input_count; ++index) {
        if (input[index] == config->stop_value) {
            *required_reads = index + 1;
            break;
        }
    }

    return WC_RESULT_OK;
}

static bool wc_values_equal(
    const int *expected,
    const int *output,
    int count
)
{
    for (int index = 0; index < count; ++index) {
        if (output[index] != expected[index]) {
            return false;
        }
    }

    return true;
}

static bool wc_valid_values(const int *values, int count)
{
    return count >= 0 && (values != NULL || count == 0);
}

/*
 * Returns true when output matches the beginning of expected.
 *
 * Empty output is a valid prefix, including of an empty expected
 * output. Returns false for invalid arguments.
 */
bool wc_values_match_prefix(
    const int *expected,
    int expected_count,
    const int *output,
    int output_count
)
{
    if (!wc_valid_values(expected, expected_count) ||
        !wc_valid_values(output, output_count) ||
        output_count > expected_count) {
        return false;
    }

    return wc_values_equal(expected, output, output_count);
}

/*
 * Returns true when output exactly matches the complete expected
 * output.
 *
 * An empty expected output is satisfied only by an empty output
 * after the condition's required input values have been read, as
 * reported by `required_input_read`. The flag is ignored otherwise.
 */
bool wc_values_satisfied(
    const int *expected,
    int expected_count,
    const int *output,
    int output_count,
    bool required_input_read
)
{
    if (!wc_valid_values(expected, expected_count) ||
        !wc_valid_values(output, output_count)) {
        return false;
    }

    if (expected_count == 0) {
        return output_count == 0 && required_input_read;
    }

    return output_count == expected_count &&
           wc_values_equal(expected, output, output_count);
}

/*
 * Copies list values, and optionally their types, into newly
 * allocated arrays owned by the caller. Empty lists still receive
 * a valid allocation.
 */
static bool wc_copy_list_values(List *list, int **values, int **types)
{
    assert(list != NULL && values != NULL);

    size_t count = (size_t)List_count(list);
    size_t allocation = count > 0 ? count : 1;

    *values = malloc(allocation * sizeof(**values));

    if (types != NULL) {
        *types = malloc(allocation * sizeof(**types));
    }

    if (*values == NULL || (types != NULL && *types == NULL)) {
        free(*values);
        *values = NULL;

        if (types != NULL) {
            free(*types);
            *types = NULL;
        }

        return false;
    }

    int index = 0;

    LIST_FOREACH(list, first, next, node) {
        const vb_value_box_t *value = node->value;

        assert(value != NULL &&
               "List value is NULL");

        (*values)[index] = value->value;

        if (types != NULL) {
            (*types)[index] = value->type;
        }

        ++index;
    }

    return true;
}

/*
 * Upper bound on the expected-output size for a configuration:
 * repetitions per input for transformed copies, and at most a sum
 * plus a separator per input otherwise.
 */
static bool wc_expected_value_bound(
    const wc_config_t *config,
    int input_count,
    int *bound
)
{
    int per_input = 2;

    if (config->condition == WC_CONDITION_TRANSFORMED_COPY &&
        config->repetitions > per_input) {
        per_input = config->repetitions;
    }

    if (input_count > INT_MAX / per_input) {
        return false;
    }

    *bound = input_count * per_input;
    return true;
}

/* Appends one value to the expected output. */
static bool wc_add_expected_value(int value, int type)
{
    assert(g_expected_output != NULL &&
           "Expected-output list is NULL");

    vb_value_box_t *expected = malloc(sizeof(*expected));

    if (expected == NULL) {
        return false;
    }

    expected->value = value;
    expected->type = type;

    List_push(g_expected_output, expected);
    return true;
}

/*
 * Builds the expected-output list from the input list and records
 * the input reads required by an empty expected output.
 *
 * Returns true on success. Returns false for an unknown condition,
 * a missing count_until stop value, arithmetic overflow, or
 * allocation failure. Invalid level data fails fast.
 */
static bool wc_build_from_config(const wc_config_t *config)
{
    List *input = get_input_list();

    assert(config != NULL &&
           "Win-condition configuration is NULL");

    assert(input != NULL &&
           "Input list is NULL");

    assert(g_expected_output != NULL &&
           "Expected-output list is NULL");

    assert(List_count(input) > 0 &&
           "Input list is empty");

    assert(List_count(g_expected_output) == 0 &&
           "Expected-output list is not empty");

    int input_count = List_count(input);
    int bound = 0;

    if (!wc_expected_value_bound(config, input_count, &bound)) {
        return false;
    }

    int *input_values = NULL;
    int *input_types = NULL;
    int *expected = malloc((size_t)bound * sizeof(*expected));
    int *sources = malloc((size_t)bound * sizeof(*sources));
    bool built = false;

    if (expected == NULL || sources == NULL ||
        !wc_copy_list_values(input, &input_values, &input_types)) {
        goto cleanup;
    }

    wc_value_writer_t writer = {
        .values = expected,
        .sources = sources,
        .capacity = bound,
        .count = 0
    };

    wc_result_t result =
        wc_build_values(config, input_values, input_count, &writer);

    assert(result != WC_RESULT_INVALID_ARGUMENT &&
           "Win-condition parameters are invalid for the input list");

    assert(result != WC_RESULT_CAPACITY_EXCEEDED &&
           "Expected-output bound is too small");

    int required_reads = 0;

    if (result != WC_RESULT_OK ||
        wc_required_input_reads(config, input_values, input_count,
                                &required_reads) != WC_RESULT_OK) {
        goto cleanup;
    }

    for (int index = 0; index < writer.count; ++index) {
        if (!wc_add_expected_value(
                expected[index],
                input_types[sources[index]])) {
            goto cleanup;
        }
    }

    g_built_input_count = input_count;
    g_required_input_reads = required_reads;
    built = true;

cleanup:
    free(input_values);
    free(input_types);
    free(expected);
    free(sources);
    return built;
}

/*
 * Returns true when the active condition's required input values
 * have been read from the input buffer.
 */
static bool wc_has_read_required_input(void)
{
    List *input = get_input_list();

    if (!g_has_active_config || input == NULL) {
        return false;
    }

    int reads = g_built_input_count - List_count(input);

    return reads >= g_required_input_reads;
}

/*
 * Parses and activates a win condition from its text definition.
 *
 * The expected-output list is recreated before building the new
 * condition. The active configuration is stored only after the
 * expected output is built successfully.
 *
 * Returns true on success and false when parsing, allocation,
 * or expected-output construction fails.
 */
bool wc_set_condition_from_text(const char *text)
{
    wc_config_t parsed_config = {
        .condition = WC_CONDITION_INVALID
    };

    if (!wc_parse_config(text, &parsed_config)) {
        return false;
    }

    if (!wc_reset_expected_output()) {
        wc_invalidate_active_condition();
        return false;
    }

    if (!wc_build_from_config(&parsed_config)) {
        wc_destroy_expected_output();
        wc_invalidate_active_condition();
        return false;
    }

    g_active_config = parsed_config;
    g_has_active_config = true;

    return true;
}

/*
 * Rebuilds the expected output using the active win-condition
 * configuration.
 *
 * Returns true on success. Returns false when no condition is
 * active, the expected-output list cannot be recreated, or the
 * builder fails.
 */
bool wc_reset_condition(void)
{
    if (!g_has_active_config) {
        return false;
    }

    if (!wc_reset_expected_output()) {
        wc_invalidate_active_condition();
        return false;
    }

    if (!wc_build_from_config(&g_active_config)) {
        wc_destroy_expected_output();
        wc_invalidate_active_condition();
        return false;
    }

    return true;
}

/*
 * Copies the active condition into config. Returns false and leaves
 * config unchanged when no condition is active.
 */
bool wc_get_condition(wc_config_t *config)
{
    if (config == NULL || !g_has_active_config) {
        return false;
    }

    *config = g_active_config;
    return true;
}

/*
 * Checks whether the current output matches the beginning of the
 * expected output.
 *
 * An empty expected output is valid only for an active win
 * condition. Returns false if the comparison cannot allocate.
 */
bool wc_matches_expected_prefix(void)
{
    List *output = bf_get_output_list();

    assert(output != NULL &&
           "Output list is NULL");

    assert(g_expected_output != NULL &&
           "Expected-output list is NULL");

    if (List_count(g_expected_output) == 0 && !g_has_active_config) {
        return false;
    }

    int *expected = NULL;
    int *actual = NULL;
    bool matches = false;

    if (wc_copy_list_values(g_expected_output, &expected, NULL) &&
        wc_copy_list_values(output, &actual, NULL)) {
        matches = wc_values_match_prefix(
            expected,
            List_count(g_expected_output),
            actual,
            List_count(output)
        );
    }

    free(expected);
    free(actual);
    return matches;
}

/*
 * Returns true when the actual output exactly matches the complete
 * expected output, using the active condition's input-read
 * requirement for an empty expected output. Returns false if the
 * comparison cannot allocate.
 */
bool wc_is_satisfied(void)
{
    List *output = bf_get_output_list();

    assert(output != NULL &&
           "Output list is NULL");

    assert(g_expected_output != NULL &&
           "Expected-output list is NULL");

    int *expected = NULL;
    int *actual = NULL;
    bool satisfied = false;

    if (wc_copy_list_values(g_expected_output, &expected, NULL) &&
        wc_copy_list_values(output, &actual, NULL)) {
        satisfied = wc_values_satisfied(
            expected,
            List_count(g_expected_output),
            actual,
            List_count(output),
            wc_has_read_required_input()
        );
    }

    free(expected);
    free(actual);
    return satisfied;
}

/* Prints the expected output for debugging. */
void wc_print_expected_output(void)
{
    if (g_expected_output == NULL) {
        printf("Expected-output list is not initialized.\n");
        return;
    }

    printf(
        "Expected-output size: %d\n",
        List_count(g_expected_output)
    );

    LIST_FOREACH(
        g_expected_output,
        first,
        next,
        node
    ) {
        const vb_value_box_t *expected = node->value;

        if (expected == NULL) {
            printf("Expected value: NULL\n");
            continue;
        }

        printf(
            "Expected value: %d, type: %d\n",
            expected->value,
            expected->type
        );
    }
}


/* Recreates an empty expected-output list. */
bool wc_reset_expected_output(void)
{
    wc_destroy_expected_output();
    return wc_create_expected_output();
}


/* Creates the expected-output list. */
bool wc_create_expected_output(void)
{
    assert(g_expected_output == NULL &&
           "Expected-output list already exists");

    g_expected_output = List_create();

    if (g_expected_output == NULL) {
        return false;
    }

    return true;
}



/* Destroys the expected-output list. */
void wc_destroy_expected_output(void)
{
    if (g_expected_output == NULL) {
        return;
    }

    List_clear_destroy(g_expected_output);
    g_expected_output = NULL;
}



int wc_get_expected_output_size(void)
{
    if (g_expected_output == NULL) {
        return 0;
    }

    return List_count(g_expected_output);
}






/* Function: wc_get_expected_output
 *------------------------------------------------------------------------------
 * Arguments:
 *	None.
 *
 * Return:
 *	Pointer to input list.
 */
List *wc_get_expected_output(void)
{
	return g_expected_output;
}
