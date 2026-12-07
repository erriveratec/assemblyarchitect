#ifndef PREFERENCES_PF_H
#define PREFERENCES_PF_H

#include <stdbool.h>

#include "localization_l10n.h"

#define PF_PREFERENCE_FILENAME "preferences.cfg"

typedef enum pf_status_t {
	PF_OK,
	PF_MISSING,
	PF_INVALID,
	PF_UNSUPPORTED_LANGUAGE,
	PF_IO_ERROR,
	PF_INVALID_ARGUMENT
} pf_status_t;

typedef struct pf_preferences_t {
	l10n_language_t language;
	bool tutorials_enabled;
} pf_preferences_t;

/* Initializes a complete record to the first-run defaults. */
void pf_default_preferences(pf_preferences_t *preferences);
/* The path is borrowed for the call. The output is written only on PF_OK. */
pf_status_t pf_load_preferences(const char *path,
                                pf_preferences_t *preferences);
/* Writes the complete record using an atomic same-directory replace. */
pf_status_t pf_save_preferences(const char *path,
                                const pf_preferences_t *preferences);
/* The path is borrowed for the call. The output is written only on PF_OK. */
pf_status_t pf_load_language(const char *path, l10n_language_t *language);
/* Returns a static diagnostic label. */
const char *pf_status_name(pf_status_t status);

#if defined(PREFERENCES_TESTING)
void pf_test_fail_replace(bool fail);
#endif

#endif
