/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A row in a .ss file is "1A.|...|..9 ; aaab...": digits belong to the
 * puzzle, A to I are the player's 1 to 9, and after the semicolon two
 * letters for each cell are its pencil marks, in base 26. Other programs'
 * files have only the digits, with 0, _ or a dot for an empty cell. */
#include "game.h"
#include "lib/ui/ui_files.h"

#define FILE_SIZE 500                   /* what is read of a file */
#define EMPTY_ROW "...|...|... ;                          \r\n"
#define BETWEEN   "-----------\r\n"

/* ---- reading ---- */

static struct {
    int row, column, mark;
    bool has_cells;                     /* in this line */
} at;

static bool is_small_letter(char c)
{
    return c >= 'a' && c <= 'z';
}

static void end_line(void)
{
    if (at.has_cells)
        at.row++;
    at.has_cells = false;
    at.column = at.mark = 0;
}

/* false: too many in the row */
static bool read_cell(char c)
{
    if (at.column >= SIDE)
        return false;
    if (c >= '0' && c <= '9') {
        game.startboard[at.row][at.column] = c;
        game.currentboard[at.row][at.column] = c;
    } else if (c >= 'A' && c <= 'I')
        game.currentboard[at.row][at.column] = c - 'A' + '1';
    at.column++;
    at.has_cells = true;
    return true;
}

static void read_marks(char high, char low)
{
    int marks = ((high - 'a') * 26 + low - 'a') << 1;

    if (at.mark < SIDE)
        game.possiblevals[at.row][at.mark++] = marks & 0x3FE;
}

static bool read_board(const char *text, int length)
{
    memset(&at, 0, sizeof(at));
    for (int i = 0; i < length && at.row < SIDE; i++) {
        char c = text[i];

        if (c == '\n')
            end_line();
        else if (c == '_' || c == '.' || (c >= '0' && c <= '9') ||
                 (c >= 'A' && c <= 'I')) {
            if (!read_cell(c))
                return false;
        } else if (is_small_letter(c) && i + 1 < length &&
                   is_small_letter(text[i + 1]))
            read_marks(c, text[++i]);
    }
    end_line();
    return at.row > 0 && !game_givens_conflict();
}

/* These may be whole, but couldn't be read: they aren't written over. The last
 * game and a puzzle being entered are all that is loaded in one run. */
static char unread[2][MAX_PATH];

bool game_is_unread(const char *path)
{
    return !rb->strcmp(unread[0], path) || !rb->strcmp(unread[1], path);
}

static void set_unread(const char *path, bool is_unread)
{
    for (int i = 0; i < 2; i++)
        if (!rb->strcmp(unread[i], path))
            unread[i][0] = '\0';
    if (is_unread)
        rb->strlcpy(unread[unread[0][0] ? 1 : 0], path, sizeof(unread[0]));
}

/* Returns the length, or -1 */
static int read_text(const char *path, char *text, size_t size)
{
    int length = -1;
    int file = ui_file_recover(path) ? rb->open(path, O_RDONLY) : -1;
    bool may_be_there = file >= 0 || !ui_file_is_missing(path);

    if (file >= 0) {
        length = rb->read(file, text, size);
        rb->close(file);
    }
    set_unread(path, length < 0 && may_be_there);
    return length;
}

bool game_load(const char *path)
{
    static char text[FILE_SIZE];
    int length = read_text(path, text, sizeof(text));

    if (length < 0)
        return false;
    game_clear();
    if (!read_board(text, length))
        return false;
    rb->strlcpy(game.filename, path, sizeof(game.filename));
    game_keep_copy();
    return true;
}

/* ---- writing ---- */

static char cell_letter(int row, int column)
{
    char number = game.currentboard[row][column];

    if (game.startboard[row][column] != '0')
        return game.startboard[row][column];
    return number == '0' ? '.' : number - '1' + 'A';
}

static void write_row(int row)
{
    char line[] = EMPTY_ROW;
    char *marks = line + SIDE + 4;

    for (int column = 0; column < SIDE; column++) {
        int value = game.possiblevals[row][column] >> 1;

        line[column + column / 3] = cell_letter(row, column);
        marks[2 * column] = value / 26 + 'a';
        marks[2 * column + 1] = value % 26 + 'a';
    }
    ui_file_write(line, sizeof(line) - 1);
}

bool game_save(const char *path)
{
    if (game_is_unread(path) || !ui_file_recover(path) ||
        !ui_file_begin(path))
        return false;
    for (int row = 0; row < SIDE; row++) {
        write_row(row);
        if (row == 2 || row == 5)
            ui_file_write(BETWEEN, sizeof(BETWEEN) - 1);
    }
    ui_file_write("\r\n", 2);
    return ui_file_finish(true) == UI_FILE_SAVED;
}
