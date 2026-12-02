#include <stdio.h>
#include "gameplay/operand_feedback_of.h"
#include "level_text_lt.h"
#include "localization_l10n.h"

int main(int argc, char **argv)
{
	if (argc != 5) {
		fprintf(stderr, "usage: localization_validate ENGLISH SPANISH LEVEL_TEXT_EN LEVEL_TEXT_ES\n");
		return 2;
	}
	bool valid = l10n_validate_files(argv[1], argv[2], stderr);
	if (!lt_validate_files(argv[3], argv[4], stderr)) {
		valid = false;
	}
	char error[512];
	of_repository_t *english = of_load_file(
		"data/operand_feedback.cfg", error, sizeof(error));
	if (english == NULL) {
		fprintf(stderr, "operand feedback: %s\n", error);
		return 1;
	}
	of_repository_t *spanish = of_load_file(
		"data/operand_feedback_es.cfg", error, sizeof(error));
	if (spanish == NULL) {
		fprintf(stderr, "operand feedback: %s\n", error);
		of_destroy(english);
		return 1;
	}
	if (!of_validate_parity(english, spanish, error, sizeof(error))) {
		fprintf(stderr, "operand feedback parity: %s\n", error);
		valid = false;
	}
	of_destroy(english);
	of_destroy(spanish);
	return valid ? 0 : 1;
}
