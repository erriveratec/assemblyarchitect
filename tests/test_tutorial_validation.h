#ifndef TEST_TUTORIAL_VALIDATION_H
#define TEST_TUTORIAL_VALIDATION_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "arrow_ar.h"
#include "tutorial_tr.h"

static inline bool test_tutorial_validation_failure(
	FILE *diagnostic, const char *path, int level_id, int step_index,
	const tutorial_step_t *step, const char *property)
{
	if (diagnostic != NULL) {
		fprintf(diagnostic, "%s (level %d, step %d \"%.63s\"): invalid %s\n",
		        path, level_id, step_index, step != NULL ? step->name : "?",
		        property);
	}
	return false;
}

static inline bool validate_production_step(
	const char *path, int level_id, int step_index,
	const tutorial_step_t *step, bool (*arrow_provider)(int), FILE *diagnostic)
{
	if (step == NULL) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "step pointer");
	}
	if (step->name[0] == '\0' ||
	    memchr(step->name, '\0', sizeof(step->name)) == NULL) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "step name");
	}
	if (step->text_message == NULL) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "text message");
	}
	if (step->box < TUTORIAL_BOX_CENTER_UP ||
	    step->box > TUTORIAL_BOX_INSTRUCTION) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "box enum");
	}
	if (step->header < TUTORIAL_HEADER_NONE ||
	    step->header > TUTORIAL_HEADER_INSTRUCTION) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "header enum");
	}
	if (step->dismiss < TUTORIAL_DISMISS_NONE ||
	    step->dismiss > TUTORIAL_DISMISS_OPERATION_ERROR) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "dismiss enum");
	}
	const int supported_highlights = TUTORIAL_HIGHLIGHT_CHALLENGE |
	    TUTORIAL_HIGHLIGHT_INPUT_BUFFER | TUTORIAL_HIGHLIGHT_OUTPUT_BUFFER |
	    TUTORIAL_HIGHLIGHT_REGISTERS | TUTORIAL_HIGHLIGHT_CODE_BOX |
	    TUTORIAL_HIGHLIGHT_IMMEDIATES | TUTORIAL_HIGHLIGHT_STEP |
	    TUTORIAL_HIGHLIGHT_FAST | TUTORIAL_HIGHLIGHT_ZERO_FLAG;
	if ((step->highlight_targets & ~supported_highlights) != 0) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "highlight target mask");
	}
	if (step->arrow_count < 0 || step->arrow_count > TUTORIAL_MAX_ARROWS) {
		return test_tutorial_validation_failure(
		    diagnostic, path, level_id, step_index, step, "arrow count");
	}
	for (int index = 0; index < step->arrow_count; index++) {
		int id = step->arrow_ids[index];
		if (id < 0 || id >= ARROW_ID_COUNT) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, step_index, step, "arrow ID");
		}
		if (arrow_provider != NULL && !arrow_provider(id) && id != AR_EXEC) {
			return test_tutorial_validation_failure(
			    diagnostic, path, level_id, step_index, step, "arrow provider");
		}
	}
	return true;
}

#endif
