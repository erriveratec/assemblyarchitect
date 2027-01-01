#include <stddef.h>

#include "gameplay/input_generation_ig.h"

#define IG_NATURAL_MIN 1
#define IG_NATURAL_MAX 9

static int natural_value(ig_random_fn random, void *random_state)
{
	return (random(random_state) % IG_NATURAL_MAX) + IG_NATURAL_MIN;
}

int ig_forced_slot_count(const input_properties_t *properties)
{
	if (properties == NULL || properties->type != NATURAL ||
	    (properties->mod != FORCE && properties->mod != INCREASE)) {
		return 0;
	}
	return properties->size / 2;
}

/*
 * Returns the 1-based position of the forced value. FORCE places it two
 * positions before INCREASE does, and at 0 (never reached) for inputs
 * shorter than four values; both are existing gameplay behavior.
 */
static int forced_position(const input_properties_t *properties, int slot)
{
	int half = properties->size / 2;
	if (properties->mod == FORCE) {
		return half + slot + IG_NATURAL_MIN - 2;
	}
	return half + slot + IG_NATURAL_MIN;
}

static int increase_value(const input_properties_t *properties,
	ig_random_fn random, void *random_state)
{
	int value = natural_value(random, random_state);
	if (value == properties->mod_num1) {
		value++;
	}
	/* Rerolls bias the input toward mod_num2. */
	for (int j = 0; j < properties->mod_num3; j++) {
		if (value == properties->mod_num2) {
			break;
		}
		value = natural_value(random, random_state);
	}
	return value;
}

ig_result_t ig_generate_values(const input_properties_t *properties,
	int forced_slot, ig_random_fn random, void *random_state,
	int *values, int capacity, int *count)
{
	if (count == NULL) {
		return IG_INVALID_ARGUMENT;
	}
	*count = 0;
	if (properties == NULL || random == NULL || values == NULL ||
	    properties->size < 0 || capacity < 0) {
		return IG_INVALID_ARGUMENT;
	}
	if (properties->type != NATURAL ||
	    (properties->mod != NONE && properties->mod != FORCE &&
	     properties->mod != INCREASE)) {
		return IG_UNSUPPORTED;
	}
	if (properties->size > capacity) {
		return IG_CAPACITY_EXCEEDED;
	}

	int position = 0;
	if (properties->mod != NONE) {
		int slots = ig_forced_slot_count(properties);
		if (slots == 0 || forced_slot >= slots) {
			return IG_INVALID_ARGUMENT;
		}
		int slot = forced_slot >= 0 ? forced_slot :
			random(random_state) % slots;
		position = forced_position(properties, slot);
	}

	for (int i = 0; i < properties->size; i++) {
		if (properties->mod == NONE) {
			values[i] = natural_value(random, random_state);
		} else if (i + 1 == position) {
			values[i] = properties->mod_num1;
		} else if (properties->mod == FORCE) {
			values[i] = natural_value(random, random_state);
			if (values[i] == properties->mod_num1) {
				values[i]++;
			}
		} else {
			values[i] = increase_value(properties, random,
				random_state);
		}
	}
	*count = properties->size;
	return IG_OK;
}
