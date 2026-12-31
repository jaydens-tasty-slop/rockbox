/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the games themselves say, such as "9x9 Easy" or "Too many mines for grid
 * size". Their code stays as its author has it, in English. A game's words are
 * its texts from PUZZLES_FIRST_OWN on: each is replaced where it stands. */
#include "touch.h"

static const char *english_word(int id)
{
    return puzzles_texts.english +
           puzzles_texts.offsets[id - UI_FIRST_APP_TEXT];
}

static bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool begins_with(const char *text, const char *word)
{
    size_t length = strlen(word);

    return !rb->strncmp(text, word, length) && !is_letter(text[length]);
}

/* The longest word that the text begins with; 0: none */
static int find_word(const char *text)
{
    int found = 0;

    for (int id = PUZZLES_FIRST_OWN;
         id < UI_FIRST_APP_TEXT + puzzles_texts.count; id++)
        if (begins_with(text, english_word(id)) &&
            (!found || strlen(english_word(id)) > strlen(english_word(found))))
            found = id;
    return found;
}

/* Between two characters, should the text be too long */
static size_t append(char *text, size_t used, const char *more, size_t length)
{
    if (used + length >= GAME_TEXT_SIZE)
        return used;
    memcpy(text + used, more, length);
    return used + length;
}

void translate_game_text(char text[GAME_TEXT_SIZE], const char *english)
{
    bool in_word = false;
    size_t used = 0;

    while (*english) {
        int id = in_word ? 0 : find_word(english);
        const char *translated = id ? ui_tr(id) : english;
        size_t length = id ? strlen(english_word(id)) : 1;

        used = append(text, used, translated, id ? strlen(translated) : 1);
        in_word = !id && is_letter(*english);
        english += length;
    }
    text[used] = '\0';
}
