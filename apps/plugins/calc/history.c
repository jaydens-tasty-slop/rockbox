/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "history.h"

void history_add(struct history *history, const char *tokens, double value)
{
    struct history_entry *entry;

    if (history->count == HISTORY_SIZE) {
        history->count--;
        for (int i = 0; i < history->count; i++)
            history->entries[i] = history->entries[i + 1];
    }
    entry = &history->entries[history->count++];
    entry->value = value;
    for (int i = 0; i <= EDITOR_MAX_TOKENS; i++) {
        entry->tokens[i] = tokens[i];
        if (tokens[i] == '\0')
            break;
    }
}

const struct history_entry *history_get(const struct history *history,
                                        int index)
{
    return &history->entries[history->count - 1 - index];
}
