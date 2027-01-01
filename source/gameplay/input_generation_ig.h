#ifndef INPUT_GENERATION_IG_H
#define INPUT_GENERATION_IG_H

/*
 * Pure input-value generation for a level's input properties. Values are
 * drawn from a caller-supplied random source, so gameplay keeps using
 * rand() while validation uses its own local generator. No buffers,
 * textures or global state are touched.
 */

/* Also the value type stored in buffer and register value boxes. */
enum input_list_type {
	NOT_ASSIGNED,
	NATURAL,
	WHOLE,
	CHAR,
	MIXED
};

enum InputMods {
	NONE,
	FORCE,
	INCREASE
};

typedef struct input_properties_t {
	int type;
	int size;
	int mod;
	int mod_num1;
	int mod_num2;
	int mod_num3;
} input_properties_t;

typedef enum ig_result_t {
	IG_OK,
	IG_INVALID_ARGUMENT,
	IG_UNSUPPORTED,	/* Input type or modifier without a generator. */
	IG_CAPACITY_EXCEEDED
} ig_result_t;

/* Returns a nonnegative pseudo-random int, like rand(). */
typedef int (*ig_random_fn)(void *state);

/*
 * Number of positions the forced value (mod_num1) may take for FORCE and
 * INCREASE inputs; 0 for inputs without a forced value.
 */
int ig_forced_slot_count(const input_properties_t *properties);

/*
 * Writes properties->size values into values. forced_slot selects the
 * forced-value position in [0, ig_forced_slot_count()); a negative slot
 * draws it from random like gameplay does. On failure *count is 0.
 */
ig_result_t ig_generate_values(const input_properties_t *properties,
	int forced_slot, ig_random_fn random, void *random_state,
	int *values, int capacity, int *count);

#endif
