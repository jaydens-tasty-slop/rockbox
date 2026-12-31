/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "chess_save.h"
#include "san.h"

#define PGN_LINE_MAX    79          /* PGN asks for less than 80 */

static void add_tag(struct mp_record *record, const char *name,
                    const char *value)
{
    char c[3] = "\\";

    mp_record_text(record, "[");
    mp_record_text(record, name);
    mp_record_text(record, " \"");
    for (; *value; value++)
    {
        c[1] = *value;
        mp_record_text(record, *value == '"' || *value == '\\' ? c : c + 1);
    }
    mp_record_text(record, "\"]\n");
}

static void add_tags(struct mp_record *record, const char *white,
                     const char *black, const char *result)
{
    char date[16];

    add_tag(record, "Event", "Casual game");
    add_tag(record, "Site", "?");
    add_tag(record, "Date", mp_record_date(date, sizeof(date), '.')
                            ? date : "????.??.??");
    add_tag(record, "Round", "-");
    add_tag(record, "White", white);
    add_tag(record, "Black", black);
    add_tag(record, "Result", result);
    mp_record_text(record, "\n");
}

/* In lines, with a space between them. Returns how long the line is now. */
static int add_word(struct mp_record *record, int column, const char *word)
{
    int length = rb->strlen(word);

    if (column > 0)
    {
        bool fits = column + 1 + length <= PGN_LINE_MAX;
        mp_record_text(record, fits ? " " : "\n");
        column = fits ? column + 1 : 0;
    }
    mp_record_text(record, word);
    return column + length;
}

static void add_moves(struct mp_record *record, const chess_move *moves,
                      int count, const char *result)
{
    static struct chess game;           /* big for a stack */
    char word[SAN_SIZE];
    int column = 0;

    chess_start(&game);
    for (int i = 0; i < count; i++)
    {
        if (i % 2 == 0)
        {
            rb->snprintf(word, sizeof(word), "%d.", i / 2 + 1);
            column = add_word(record, column, word);
        }
        san_play(&game, moves[i], word);
        column = add_word(record, column, word);
    }
    add_word(record, column, result);
    mp_record_text(record, "\n");
}

enum mp_record_result chess_save_pgn(const chess_move *moves, int count,
                                     const char *white, const char *black,
                                     int winner)
{
    static const char *const results[] = { "*", "1/2-1/2", "1-0", "0-1" };
    struct mp_record record;

    mp_record_open(&record, CHESS_SAVE_FOLDER, CHESS_SAVE_FILE);
    if (record.old_length > 0)
        mp_record_text(&record, "\n");  /* an empty line between games */
    add_tags(&record, white, black, results[winner + 2]);
    add_moves(&record, moves, count, results[winner + 2]);
    return mp_record_close(&record);
}
