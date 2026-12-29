#ifndef PORT_SETTINGS_FIELDS_H
#define PORT_SETTINGS_FIELDS_H

/* The fixed fields of the settings and settings.txt's text (core/src/aurora/settings_fields.c), for the one file of a
 * game that reads and writes it (port/src/aurora/settings_aurora.c). Everybody else: port/settings.h. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortSettingsField {
    const char* key;
    int* value; /* NULL: the frame rate, a string */
    int min, max;
} PortSettingsField;
/* all of them, in settings.txt's order */
const PortSettingsField* portSettingsFields(int* count);
/* field i from text, clamped */
void portSettingsFieldSet(int i, const char* value);
/* what settings.txt gets for field i (the player's own while a run's value holds it); the frame rate's text */
int portSettingsFieldSaved(int i);
const char* portSettingsFramerateSaved(void);
/* field i is at a value for this run only, which the player hasn't changed since */
int portSettingsFieldHeld(int i);
/* text is field i's saved value while a run's holds it (said without ending the run's when the player changed it) */
int portSettingsFieldHeldIs(int i, const char* text);

/* the fields as they are now are the defaults (portSettingsDefault): once, before settings.txt is read */
void portSettingsDefaultsTake(void);
/* key=value lines, each set: a field or a feature's own (portSettingsExtraSet). Written into while it is read. */
void portSettingsTextRead(char* text);
/* $TTYD_SET_<key> of the fields, for this run (after portSettingsTextRead) */
void portSettingsRunOverridesTake(void);
/* settings.txt as a write now would make it (malloc'd: free it), NULL without memory */
char* portSettingsTextMake(void);
/* key's value in such a text, without setting anything; def when it has none */
int portSettingsTextValue(const char* text, const char* key, int def);
/* who holds the saves now (portSettingsHoldSavesFor), 0: nobody */
int portSettingsSavesHeld(void);

#ifdef __cplusplus
}
#endif

#endif
