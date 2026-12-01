#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "gameplay/operand_feedback_of.h"
#include "localization_l10n.h"
#include "ui/instruction_feedback_if.h"

static bool left_press;
static bool left_down;
static bool right_down;
static bool consume_suppressed_left;
static bool consume_suppressed_right;
static bool fail_parity;
static bool fail_spanish_load;
static bool fail_header;
static int fail_message_at = -1;
static int consume_count;
static int draw_count;
static int hint_count;
static int destroy_repository_count;
static int load_count;
static int message_attempt_count;
static int freed_message_count;
static size_t created_message_count;
static l10n_language_t test_language = L10N_ENGLISH;
static l10n_language_t test_shared_hint_language = L10N_ENGLISH;
static uint64_t test_revision = 1;
static l10n_language_t last_draw_language;
static l10n_language_t last_hint_language;
static bool fail_shared_hint_refresh;
static bool last_shared_refresh_retry;
static int shared_refresh_count;
SDL_Color C_GREY = {128, 128, 128, 255};
static int english_repository_storage;
static int spanish_repository_storage;
static tx_styled_text_t *created_messages[64];
static texture_t english_header;
static texture_t spanish_header;

static of_definition_t english_definitions[] = {
	{
		.name = "mov_output_buffer_as_source",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning INVALID SOURCE OPERAND\n\n"
		        "Output Buffer [ob] is write-only.\n\n"
		        "@directive Write rax to [ob]:\n"
		        "@syntax MOV [ob], rax"
	},
	{
		.name = "mov_input_buffer_as_destination",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning INVALID DESTINATION OPERAND\n\n"
		        "Input Buffer [ib] is read-only.\n\n"
		        "@directive Read [ib] into a Register:\n"
		        "@syntax MOV rax, [ib]"
	},
	{
		.name = "mov_buffer_to_buffer",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning COMBINATION NOT ALLOWED\n\n"
		        "MOV cannot copy directly between buffers.\n\n"
		        "@directive Move through a Register:\n"
		        "@syntax MOV rax, [ib]\n"
		        "@syntax MOV [ob], rax"
	},
	{
		.name = "incompatible_operand_generic",
		.diagnostic_id = CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning OPERAND COMBINATION NOT ALLOWED\n\n"
		        "This operand is not valid in the selected position.\n\n"
		        "@directive Select a compatible operand."
	}
};

static of_definition_t spanish_definitions[] = {
	{
		.name = "mov_output_buffer_as_source",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning OPERANDO DE ORIGEN INVÁLIDO\n\n"
		        "Output Buffer [ob] es de solo escritura.\n\n"
		        "@directive Escribe rax en [ob]:\n"
		        "@syntax MOV [ob], rax"
	},
	{
		.name = "mov_input_buffer_as_destination",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning OPERANDO DE DESTINO INVÁLIDO\n\n"
		        "Input Buffer [ib] es de solo lectura.\n\n"
		        "@directive Carga [ib] en un Registro:\n"
		        "@syntax MOV rax, [ib]"
	},
	{
		.name = "mov_buffer_to_buffer",
		.diagnostic_id = CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning COMBINACIÓN NO PERMITIDA\n\n"
		        "MOV no puede copiar directamente entre buffers.\n\n"
		        "@directive Mueve el valor mediante un Registro:\n"
		        "@syntax MOV rax, [ib]\n"
		        "@syntax MOV [ob], rax"
	},
	{
		.name = "incompatible_operand_generic",
		.diagnostic_id = CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC,
		.box = TX_CENTER_BOX, .large_box = true,
		.header = TX_INS_FEEDBACK, .dismiss = OF_DISMISS_MOUSE_PRESS,
		.text = "@warning COMBINACIÓN DE OPERANDOS NO PERMITIDA\n\n"
		        "Este operando no es válido en la posición seleccionada.\n\n"
		        "@directive Selecciona un operando compatible."
	}
};

static bool test_is_spanish_repository(const of_repository_t *repository)
{
	return repository == (const of_repository_t *)&spanish_repository_storage;
}

static of_repository_t *test_of_load_file(
	const char *path, char *error, size_t error_size)
{
	assert(path != NULL && error != NULL && error_size > 0);
	load_count++;
	error[0] = '\0';
	if (strstr(path, "fixture-en.cfg") != NULL) {
		return (of_repository_t *)&english_repository_storage;
	}
	if (strstr(path, "fixture-es.cfg") != NULL) {
		if (fail_spanish_load) {
			snprintf(error, error_size, "test Spanish repository load failure");
			return NULL;
		}
		return (of_repository_t *)&spanish_repository_storage;
	}
	snprintf(error, error_size, "unexpected feedback fixture path");
	return NULL;
}

static bool test_of_validate_parity(
	const of_repository_t *english, const of_repository_t *spanish,
	char *error, size_t error_size)
{
	assert(english == (const of_repository_t *)&english_repository_storage);
	assert(spanish == (const of_repository_t *)&spanish_repository_storage);
	if (fail_parity) {
		snprintf(error, error_size, "test parity failure");
		return false;
	}
	error[0] = '\0';
	return true;
}

static void test_of_destroy(of_repository_t *repository)
{
	if (repository == NULL) return;
	assert(repository == (of_repository_t *)&english_repository_storage ||
	       repository == (of_repository_t *)&spanish_repository_storage);
	destroy_repository_count++;
}

static size_t test_of_definition_count(const of_repository_t *repository)
{
	assert(repository == (const of_repository_t *)&english_repository_storage ||
	       repository == (const of_repository_t *)&spanish_repository_storage);
	return sizeof(english_definitions) / sizeof(english_definitions[0]);
}

static const of_definition_t *test_of_definition_at(
	const of_repository_t *repository, size_t index)
{
	assert(index < test_of_definition_count(repository));
	return test_is_spanish_repository(repository)
		? &spanish_definitions[index] : &english_definitions[index];
}

static const of_definition_t *test_of_resolve(
	const of_repository_t *repository, ce_operand_feedback_id_t diagnostic_id)
{
	for (size_t index = 0; index < test_of_definition_count(repository); index++) {
		const of_definition_t *definition =
			test_of_definition_at(repository, index);
		if (definition->diagnostic_id == diagnostic_id) return definition;
	}
	return test_of_definition_at(repository, 3);
}

static tx_styled_text_t *test_create_styled_text_box_message(
	const tx_text_box_options_t *options, const char *text,
	tx_text_layout_info_t *layout)
{
	assert(options != NULL && options->position == TX_CENTER_BOX);
	assert(options->large_box && !options->large_text);
	assert(text != NULL && text[0] != '\0');
	int attempt = message_attempt_count++;
	if (layout != NULL) {
		*layout = (tx_text_layout_info_t){.required_rows = 2, .visible_rows = 2};
	}
	if (attempt == fail_message_at) return NULL;
	assert(created_message_count < sizeof(created_messages) /
	       sizeof(created_messages[0]));
	tx_styled_text_t *message = calloc(1, sizeof(*message));
	assert(message != NULL);
	created_messages[created_message_count++] = message;
	return message;
}

static void test_free_styled_text(tx_styled_text_t *message)
{
	if (message != NULL) freed_message_count++;
	free(message);
}

static texture_t *test_create_text_texture(const char *text, SDL_Color color)
{
	(void)color;
	if (fail_header) return NULL;
	if (strcmp(text, "INSTRUCTION FEEDBACK") == 0) return &english_header;
	if (strcmp(text, "RETROALIMENTACIÓN") == 0) return &spanish_header;
	return NULL;
}

static void test_free_texture(texture_t *texture)
{
	if (texture == NULL) return;
	assert(texture == &english_header || texture == &spanish_header);
}

static void test_draw_styled_text_box_message_with_header(
	const tx_text_box_options_t *options, const tx_styled_text_t *message,
	texture_t *header)
{
	assert(options != NULL && message != NULL);
	assert(options->large_box && !options->large_text);
	assert(header == &english_header || header == &spanish_header);
	last_draw_language = header == &spanish_header ? L10N_SPANISH : L10N_ENGLISH;
	draw_count++;
}

static void test_bottom_msg(
	const tx_text_box_options_t *options, int message_id)
{
	assert(options != NULL && options->position == TX_CENTER_BOX);
	assert(options->large_box && !options->large_text);
	assert(message_id == TX_MSG_CLICKANY);
	last_hint_language = test_shared_hint_language;
	hint_count++;
}

static bool test_refresh_global_msgs(bool retry_failed_revision)
{
	shared_refresh_count++;
	last_shared_refresh_retry = retry_failed_revision;
	if (fail_shared_hint_refresh) return false;
	test_shared_hint_language = test_language;
	return true;
}

static bool test_left_pressed(void)
{
	return left_press;
}

static void test_consume_pointer_input(bool suppress_held_releases)
{
	consume_count++;
	consume_suppressed_left = suppress_held_releases && left_down;
	consume_suppressed_right = suppress_held_releases && right_down;
	left_press = false;
}

static uint64_t test_l10n_revision(void)
{
	return test_revision;
}

static l10n_language_t test_l10n_current_language(void)
{
	return test_language;
}

static l10n_result_t test_l10n_lookup_key_for_language(
	l10n_language_t language, l10n_key_t key)
{
	assert(key == L10N_KEY_DIALOG_INSTRUCTION_FEEDBACK_HEADING);
	if (language == L10N_ENGLISH) {
		return (l10n_result_t){L10N_OK, "INSTRUCTION FEEDBACK"};
	}
	return (l10n_result_t){L10N_OK, "RETROALIMENTACIÓN"};
}

static const char *test_l10n_language_code(l10n_language_t language)
{
	return language == L10N_ENGLISH ? "en" :
	       language == L10N_SPANISH ? "es" : NULL;
}

#define of_load_file test_of_load_file
#define of_validate_parity test_of_validate_parity
#define of_destroy test_of_destroy
#define of_definition_count test_of_definition_count
#define of_definition_at test_of_definition_at
#define of_resolve test_of_resolve
#define tx_create_styled_text_box_message test_create_styled_text_box_message
#define tx_free_styled_text test_free_styled_text
#define dw_create_text_tex test_create_text_texture
#define dw_free_texture test_free_texture
#define tx_draw_styled_text_box_message_with_header test_draw_styled_text_box_message_with_header
#define tx_bottom_msg test_bottom_msg
#define tx_refresh_global_msgs test_refresh_global_msgs
#define ms_left_pressed test_left_pressed
#define ms_consume_pointer_input test_consume_pointer_input
#define l10n_revision test_l10n_revision
#define l10n_current_language test_l10n_current_language
#define l10n_language_code test_l10n_language_code
#define l10n_lookup_key_for_language test_l10n_lookup_key_for_language
#include "../source/ui/instruction_feedback_if.c"
#undef of_load_file
#undef of_validate_parity
#undef of_destroy
#undef of_definition_count
#undef of_definition_at
#undef of_resolve
#undef tx_create_styled_text_box_message
#undef tx_free_styled_text
#undef dw_create_text_tex
#undef dw_free_texture
#undef tx_draw_styled_text_box_message_with_header
#undef tx_bottom_msg
#undef tx_refresh_global_msgs
#undef ms_left_pressed
#undef ms_consume_pointer_input
#undef l10n_revision
#undef l10n_current_language
#undef l10n_language_code
#undef l10n_lookup_key_for_language

static void reset_test_state(void)
{
	ifb_destroy();
	left_press = false;
	left_down = false;
	right_down = false;
	consume_suppressed_left = false;
	consume_suppressed_right = false;
	fail_parity = false;
	fail_spanish_load = false;
	fail_header = false;
	fail_shared_hint_refresh = false;
	fail_message_at = -1;
	consume_count = 0;
	draw_count = 0;
	hint_count = 0;
	load_count = 0;
	message_attempt_count = 0;
	freed_message_count = 0;
	created_message_count = 0;
	test_language = L10N_ENGLISH;
	test_shared_hint_language = L10N_ENGLISH;
	test_revision = 1;
	last_draw_language = L10N_ENGLISH;
	last_hint_language = L10N_ENGLISH;
	last_shared_refresh_retry = false;
	shared_refresh_count = 0;
}

static bool init_feedback(void)
{
	char english_path[] = "fixture-en.cfg";
	char spanish_path[] = "fixture-es.cfg";
	bool initialized = ifb_init(english_path, spanish_path);
	english_path[0] = 'x';
	spanish_path[0] = 'x';
	return initialized;
}

static void test_failed_initialization_is_destroyable(void)
{
	reset_test_state();
	fail_spanish_load = true;
	assert(!init_feedback());
	assert(!ifb_is_active());
	ifb_destroy();
	assert(destroy_repository_count == 1);

	fail_spanish_load = false;
	fail_header = true;
	assert(!init_feedback());
	assert(!ifb_is_active());
	assert(created_message_count == 4);
	assert(freed_message_count == 4);
	ifb_destroy();
	ifb_destroy();
}

static void test_open_draw_and_left_dismissal(void)
{
	reset_test_state();
	assert(init_feedback());
	assert(load_count == 2);
	int initial_loads = load_count;
	assert(ifb_init("fixture-en.cfg", "fixture-es.cfg"));
	assert(load_count == initial_loads);

	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id = CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE
	};
	left_down = true;
	assert(ifb_open(&diagnostic));
	assert(ifb_is_active());
	assert(consume_count == 1 && consume_suppressed_left);
	assert(ifb_open(&diagnostic));
	assert(consume_count == 1);
	ifb_draw();
	assert(draw_count == 1 && hint_count == 1);
	assert(last_draw_language == L10N_ENGLISH);
	assert(last_hint_language == L10N_ENGLISH);

	left_press = true;
	left_down = true;
	right_down = true;
	assert(ifb_update(true));
	assert(!ifb_is_active());
	assert(consume_suppressed_left && consume_suppressed_right);
	assert(consume_count == 2);
	assert(!ifb_update(true));
	ifb_destroy();
	assert(created_message_count == 4);
}

static void test_refresh_is_transactional_and_preserves_modal(void)
{
	reset_test_state();
	assert(init_feedback());
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id = CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE
	};
	assert(ifb_open(&diagnostic));
	ifb_entry_t *previous_entry = g_feedback.active_entry;
	int previous_loads = load_count;
	test_language = L10N_SPANISH;
	test_revision = 2;
	assert(!ifb_update(false));
	assert(load_count == previous_loads + 2);
	assert(g_feedback.asset_revision == 2);
	assert(g_feedback.active);
	assert(g_feedback.active_id ==
	       CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE);
	assert(g_feedback.active_entry != previous_entry);
	assert(consume_count == 1);
	ifb_draw();
	assert(last_draw_language == L10N_SPANISH);
	assert(last_hint_language == L10N_SPANISH);

	previous_entry = g_feedback.active_entry;
	test_language = L10N_ENGLISH;
	test_revision = 3;
	fail_message_at = message_attempt_count + 2;
	previous_loads = load_count;
	assert(!ifb_update(false));
	assert(g_feedback.asset_revision == 2);
	assert(g_feedback.failed_revision == 3);
	assert(g_feedback.active_entry == previous_entry);
	assert(load_count == previous_loads + 2);
	int failed_attempts = message_attempt_count;
	ifb_draw();
	ifb_draw();
	assert(message_attempt_count == failed_attempts);
	assert(load_count == previous_loads + 2);
	assert(last_draw_language == L10N_SPANISH);
	assert(last_hint_language == L10N_SPANISH);
	assert(consume_count == 1);

	fail_message_at = -1;
	assert(ifb_open(&diagnostic));
	assert(g_feedback.asset_revision == 3);
	assert(g_feedback.active);
	assert(g_feedback.active_id ==
	       CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE);
	assert(g_feedback.active_entry != previous_entry);
	assert(last_draw_language == L10N_SPANISH);
	int successful_loads = load_count;
	assert(!ifb_update(false));
	assert(load_count == successful_loads);
	ifb_draw();
	assert(last_draw_language == L10N_ENGLISH);
	assert(last_hint_language == L10N_ENGLISH);
	assert(consume_count == 1);

	left_press = true;
	assert(ifb_update(true));
	assert(!ifb_is_active());
	assert(consume_count == 2);
	ifb_destroy();
}

static void test_closed_modal_uses_current_language_on_open(void)
{
	reset_test_state();
	assert(init_feedback());
	int initial_loads = load_count;
	test_language = L10N_SPANISH;
	test_revision = 2;
	assert(!ifb_update(true));
	assert(load_count == initial_loads);
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id = CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION
	};
	assert(ifb_open(&diagnostic));
	assert(g_feedback.asset_revision == 2);
	assert(g_feedback.active_entry->definition->diagnostic_id ==
	       CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION);
	assert(strstr(g_feedback.active_entry->definition->text,
	              "@directive Carga [ib] en un Registro:") != NULL);
	assert(strstr(g_feedback.active_entry->definition->text,
	              "@syntax MOV rax, [ib]") != NULL);
	assert(load_count == initial_loads + 2);
	ifb_draw();
	assert(last_draw_language == L10N_SPANISH);
	assert(last_hint_language == L10N_SPANISH);
	ifb_destroy();
}

static void test_shared_hint_failure_keeps_modal_coherent(void)
{
	reset_test_state();
	assert(init_feedback());
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id =
			CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION
	};
	assert(ifb_open(&diagnostic));
	ifb_draw();
	assert(last_draw_language == L10N_ENGLISH);
	assert(last_hint_language == L10N_ENGLISH);
	ifb_entry_t *previous_entry = g_feedback.active_entry;
	int previous_refreshes = shared_refresh_count;

	fail_shared_hint_refresh = true;
	test_language = L10N_SPANISH;
	test_revision = 2;
	assert(!ifb_update(false));
	assert(g_feedback.asset_revision == 1);
	assert(g_feedback.failed_revision == 2);
	assert(g_feedback.active_entry == previous_entry);
	assert(shared_refresh_count == previous_refreshes + 1);
	assert(!last_shared_refresh_retry);
	ifb_draw();
	assert(last_draw_language == L10N_ENGLISH);
	assert(last_hint_language == L10N_ENGLISH);
	assert(ifb_is_active());
	assert(consume_count == 1);

	fail_shared_hint_refresh = false;
	assert(ifb_open(&diagnostic));
	assert(last_shared_refresh_retry);
	assert(g_feedback.asset_revision == 2);
	assert(g_feedback.active_entry != previous_entry);
	ifb_draw();
	assert(last_draw_language == L10N_SPANISH);
	assert(last_hint_language == L10N_SPANISH);
	assert(ifb_is_active());
	assert(consume_count == 1);
	ifb_destroy();
}

static void test_all_diagnostics_in_both_languages(void)
{
	static const ce_operand_feedback_id_t diagnostics[] = {
		CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE,
		CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION,
		CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER,
		CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC
	};
	reset_test_state();
	assert(init_feedback());
	for (int language = L10N_ENGLISH; language <= L10N_SPANISH; language++) {
		test_language = (l10n_language_t)language;
		if (language == L10N_SPANISH) test_revision++;
		for (size_t index = 0;
		     index < sizeof(diagnostics) / sizeof(diagnostics[0]); index++) {
			ce_diagnostic_t diagnostic = {
				.result = CE_INCOMPATIBLE_OPERAND,
				.feedback_id = diagnostics[index]
			};
			assert(ifb_open(&diagnostic));
			assert(g_feedback.active_entry->definition->diagnostic_id ==
			       diagnostics[index]);
			const char *text = g_feedback.active_entry->definition->text;
			if (diagnostics[index] ==
			    CE_OPERAND_FEEDBACK_MOV_INPUT_BUFFER_AS_DESTINATION) {
				assert(strstr(text, language == L10N_ENGLISH ?
				              "Read [ib] into a Register:" :
				              "Carga [ib] en un Registro:") != NULL);
			} else if (diagnostics[index] ==
			           CE_OPERAND_FEEDBACK_MOV_BUFFER_TO_BUFFER) {
				assert(strstr(text, language == L10N_ENGLISH ?
				              "Move through a Register:" :
				              "Mueve el valor mediante un Registro:") != NULL);
				assert(strstr(text, "@syntax MOV rax, [ib]") != NULL);
				assert(strstr(text, "@syntax MOV [ob], rax") != NULL);
			}
			ifb_draw();
			assert(last_draw_language == (l10n_language_t)language);
			assert(last_hint_language == (l10n_language_t)language);
			left_press = true;
			left_down = true;
			assert(ifb_update(true));
			assert(!ifb_is_active());
			left_down = false;
		}
	}
	ifb_destroy();
}

static void test_right_press_does_not_dismiss(void)
{
	reset_test_state();
	assert(init_feedback());
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id = CE_OPERAND_FEEDBACK_MOV_OUTPUT_BUFFER_AS_SOURCE
	};
	assert(ifb_open(&diagnostic));
	right_down = true;
	assert(ifb_update(true));
	assert(ifb_is_active());
	assert(consume_count == 2);
	assert(!consume_suppressed_right);
	ifb_destroy();
}

static void test_refresh_failure_points_and_generic_diagnostic(void)
{
	static const int failure_points[] = {0, 2, 3};
	reset_test_state();
	assert(init_feedback());
	ce_diagnostic_t diagnostic = {
		.result = CE_INCOMPATIBLE_OPERAND,
		.feedback_id = CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC
	};
	assert(ifb_open(&diagnostic));
	assert(g_feedback.active_entry->definition->diagnostic_id ==
	       CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC);
	for (size_t index = 0;
	     index < sizeof(failure_points) / sizeof(failure_points[0]); index++) {
		if (test_language == L10N_ENGLISH) test_language = L10N_SPANISH;
		else test_language = L10N_ENGLISH;
		test_revision++;
		ifb_entry_t *previous_entry = g_feedback.active_entry;
		fail_message_at = message_attempt_count + failure_points[index];
		assert(!ifb_update(false));
		assert(g_feedback.active_entry == previous_entry);
		assert(g_feedback.active_id ==
		       CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC);
		fail_message_at = -1;
		assert(ifb_open(&diagnostic));
		assert(g_feedback.active);
		assert(g_feedback.active_id ==
		       CE_OPERAND_FEEDBACK_INCOMPATIBLE_OPERAND_GENERIC);
		assert(g_feedback.active_entry != previous_entry);
		assert(g_feedback.asset_revision == test_revision);
	}
	ifb_destroy();
}

int main(void)
{
	test_failed_initialization_is_destroyable();
	test_open_draw_and_left_dismissal();
	test_refresh_is_transactional_and_preserves_modal();
	test_closed_modal_uses_current_language_on_open();
	test_shared_hint_failure_keeps_modal_coherent();
	test_all_diagnostics_in_both_languages();
	test_right_press_does_not_dismiss();
	test_refresh_failure_points_and_generic_diagnostic();
	return 0;
}
