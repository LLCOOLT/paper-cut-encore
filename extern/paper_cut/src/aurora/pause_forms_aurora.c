/* The features' Start menu forms (core/include/port/pause_forms.h), as they
 * register at start. Kept here, not in pause_settings_aurora.c: that file's
 * statics are the Start menu's own block (port/companion_section.h), which
 * the second screen's copy of the menu swaps for its own, whose bss starts
 * empty: the list there was empty, and its Settings tab had no form rows. */
#include "port/pause_forms.h"
#include "port/registry_full.h"
#include <string.h>

const PortPauseForm* gPortPauseForms[PORT_PAUSE_FORMS_MAX];
int gPortPauseFormCount;

void portPauseAddForm(const PortPauseForm* form) {
    if (gPortPauseFormCount < PORT_PAUSE_FORMS_MAX) {
        gPortPauseForms[gPortPauseFormCount++] = form;
    } else {
        portRegistryFull("pause forms", PORT_PAUSE_FORMS_MAX);
    }
}

void portPauseSetForm(const char* section, const PortPauseForm* form) {
    int i, n = 0;
    for (i = 0; i < gPortPauseFormCount; i++) {
        const PortPauseForm* f = gPortPauseForms[i];
        if (f->section == NULL || strcmp(f->section, section) != 0) {
            gPortPauseForms[n++] = f;
        } else if (form != NULL) {
            gPortPauseForms[n++] = form;
            form = NULL; /* (in the place of the first of them) */
        }
    }
    gPortPauseFormCount = n;
    if (form != NULL) {
        portPauseAddForm(form);
    }
}
