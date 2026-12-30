#ifndef PAGES_SETTINGS_ROWS_H
#define PAGES_SETTINGS_ROWS_H

#include "pages/own.h"
#include "start_settings.h"

/** @file What the pages say of the settings a session starts with. */

/** What the user's file says of setting, NULL for nothing. */
const char *start_value(const page_facts *facts, start_setting setting);

/** What overrules it here, as start_overruled has it; NULL for nothing. */
const cJSON *start_overruling(const page_facts *facts, start_setting setting);

/** What a session here starts with, NULL where that is left to Claude Code or not known. */
const char *start_value_here(const page_facts *facts, start_setting setting);

/** The one of START_MODELS or START_MODES that is value, NULL for one this program has no name for. */
const start_choice *start_choice_of(start_setting setting, const char *value);

/** What Claude Code calls value; value itself, made visible, where this program has no name for it. */
const char *start_label(page_texts *texts, start_setting setting, const char *value);

/** What sets overruling, of start_overruled or auto_mode_named: the variable, if one does, and where it stands. */
const char *setter_said(const claude_pages *pages, page_texts *texts, const cJSON *overruling);

/** Where setter, of add_setter (settings_layers.h), stands. */
const char *setting_place(const claude_pages *pages, page_texts *texts, const cJSON *setter);

/** path as the page tells it. */
const char *path_said(const claude_pages *pages, page_texts *texts, const char *path);

/** The cell of Home: what the file says, or how much of it does not hold. */
terminal_cell settings_said(const claude_pages *pages, page_texts *texts);

#endif
