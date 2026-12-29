#ifndef PLUGINS_H
#define PLUGINS_H

#include "program/asker.h"

/**
 * Asks for {installed, offered}. `installed` is an array of {id, name, marketplace, version, scope, isOn, isBuiltIn,
 * summary, errors}: `id` is what a change names it by, `isBuiltIn` whether it came with Claude Code, `errors` the texts
 * of what is wrong with it. `offered` is an array of {id, name, marketplace, summary}, what the user's marketplaces have
 * and they do not. What cannot be seen in `name` and `marketplace` stands there as its number (visible_text.h), so only `id`
 * names the plugin to Claude Code. What Claude Code does not say is null. Nothing of a plugin's servers is in it, since their
 * settings may hold keys.
 */
extern const spisor_program_question CLAUDE_PLUGINS_QUESTION;

typedef enum plugin_change {
    PLUGIN_SWITCH_ON,
    PLUGIN_SWITCH_OFF,
    PLUGIN_UPDATE,
    PLUGIN_ADD,
    PLUGIN_REMOVE,
    PLUGIN_ADD_MARKETPLACE
} plugin_change;

/**
 * Changes a plugin, asked with what plugin_change_words answers: {isDone, message, needsRestart, command}. `message` is
 * Claude Code's own, null when it says none. `isDone` is true as well for one that was as wanted before. `needsRestart` is
 * whether a session that is open keeps the plugin as it was. `command` is null but where it is not done because the
 * plugin's marketplace wants to run something on this computer: {plugin, marketplace, text, agreement}, whose plugin of
 * which marketplace it is for, the command as it would run, and what a yes to exactly that is given as. What cannot be seen
 * in `plugin`, `marketplace`, `text` and `message` stands there as its number (visible_text.h).
 */
extern const spisor_program_question CLAUDE_PLUGIN_CHANGE;

/**
 * The words of `change` for the plugin `id`, or for the address or folder of a marketplace, in the `scope` it is
 * installed in, NULL to have Claude Code find it, and with the `agreement` the user gave to a command, NULL for none; freed
 * by the caller, NULL when memory runs out.
 */
cJSON *plugin_change_words(plugin_change change, const char *id, const char *scope, const char *agreement);

#endif
