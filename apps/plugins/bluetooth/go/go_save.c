/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "go_save.h"

#define MOVES_PER_LINE  10

static void add_property(struct mp_record *record, const char *name,
                         const char *value)
{
    char c[3] = "\\";

    if (!*value)
        return;
    mp_record_text(record, name);
    mp_record_text(record, "[");
    for (; *value; value++)
    {
        c[1] = *value;
        mp_record_text(record, *value == ']' || *value == '\\' ? c : c + 1);
    }
    mp_record_text(record, "]");
}

static void add_number(struct mp_record *record, const char *name, int number)
{
    char value[12];

    rb->snprintf(value, sizeof(value), "%d", number);
    add_property(record, name, value);
}

/* "[cd]": the column, then the row from the top, where the game counts from
 * Black's side; "[]" is a pass */
static void add_point(struct mp_record *record, int size, int point)
{
    char value[] = { '[', 'a' + point % size, 'a' + size - 1 - point / size,
                     ']', '\0' };

    mp_record_text(record, point == GO_PASS ? "[]" : value);
}

static void add_handicap(struct mp_record *record, const struct go *game)
{
    int points[GO_HANDICAP_MAX];
    int count = go_handicap_points(game->size, game->handicap, points);

    add_number(record, "HA", game->handicap);
    mp_record_text(record, "AB");
    for (int i = 0; i < count; i++)
        add_point(record, game->size, points[i]);
    mp_record_text(record, "PL[W]");
}

static void add_moves(struct mp_record *record, const struct go *game)
{
    bool black = !game->handicap;

    for (int i = 0; i < game->moves; i++, black = !black)
    {
        if (i % MOVES_PER_LINE == 0)
            mp_record_text(record, "\n");
        mp_record_text(record, black ? ";B" : ";W");
        add_point(record, game->size, game->list[i]);
    }
}

enum mp_record_result go_save_sgf(const struct go *game, const char *komi,
                                  const char *black, const char *white,
                                  const char *result)
{
    struct mp_record record;
    char date[16];

    mp_record_open(&record, GO_SAVE_FOLDER, GO_SAVE_FILE);
    mp_record_text(&record, "(;GM[1]FF[4]CA[UTF-8]AP[Rockbox]");
    add_number(&record, "SZ", game->size);
    if (mp_record_date(date, sizeof(date), '-'))
        add_property(&record, "DT", date);
    add_property(&record, "PB", black);
    add_property(&record, "PW", white);
    add_property(&record, "KM", komi);
    add_property(&record, "RE", result);
    if (game->handicap)
        add_handicap(&record, game);
    add_moves(&record, game);
    mp_record_text(&record, ")\n");
    return mp_record_close(&record);
}
