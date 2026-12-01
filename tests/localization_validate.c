#include <stdio.h>
#include "localization_l10n.h"

int main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: localization_validate ENGLISH SPANISH\n");
		return 2;
	}
	return l10n_validate_files(argv[1], argv[2], stderr) ? 0 : 1;
}
