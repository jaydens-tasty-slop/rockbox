/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A game in Goban: a cut at any write, a full card or one that fails for a
 * moment leaves the old game or the new one, and the unsaved game that Goban
 * keeps for itself goes only when the other was saved. */
#include <sys/mman.h>
#include "screens.h"

#define CONFIG_LCD 1
#define LCD_WIDTH 128
#define LCD_HEIGHT 160
#define LCD_DEPTH 16
#define HAVE_LCD_COLOR
#undef CONFIG_KEYPAD
#define SANSA_FUZE_PAD 40
#define CONFIG_KEYPAD SANSA_FUZE_PAD
#define PLUGIN_GAMES_DIR ""
#define PLUGIN_BUFFER_SIZE 0x20000
#define LCD_RGBPACK(r, g, b) 0
typedef unsigned short fb_data;

#include "../../goban/goban.h"
#undef DEFAULT_SAVE_DIR                 /* the card's root: no folders */
#define DEFAULT_SAVE_DIR ""
#include "../../goban/util.c"
#include "../../goban/board.c"
#include "../../goban/sgf_storage.c"
#include "../../goban/sgf.c"
#include "../../goban/sgf_parse.c"
#include "../../goban/game.c"
#include "../../goban/sgf_output.c"

/* ---- of the parts left out ---- */

bool auto_show_comments, disable_shutdown;
unsigned int autosave_time, autosave_counter;
unsigned short cursor_pos;
struct stack_t parse_stack;
enum play_mode_t play_mode;
void setup_display(void) {}
void draw_screen_display(void) {}
void clear_marks_display(void) {}
void set_mark_display(unsigned short pos, unsigned char mark)
{
    (void)pos, (void)mark;
}
void set_comment_display(bool value) { (void)value; }
void move_display(unsigned short pos) { (void)pos; }

/* ---- the test ---- */

#define GAME "/a game.sgf"
#define OLD_MOVES 5
#define COPY_OF(name) name UI_FILE_UNFINISHED

enum { SAVED = 1, NOT_SAVED, OLD_AND_KEPT, NEW_GAME, LOST, HALF, FAULT };

static long failures, tried;
static const char *what;
static long when;
static int length, moves;
static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];

/* What the files are to hold: written here on a card without faults */
static struct texts { char old[30000], new[30000]; } *texts;

static void check(bool is_good, const char *wanted)
{
    tried++;
    if (is_good || failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls, %d moves\n", what, wanted, when,
           length, moves);
}

static bool play(int from, int to)
{
    for (int i = from; i < to; i++)
        if (!play_move_sgf(POS(i % 19, i / 19), i % 2 ? WHITE : BLACK))
            return false;
    set_game_modified();
    return true;
}

static bool start_goban(void)
{
    static char stack[MAX_BOARD_SIZE * MAX_BOARD_SIZE * 2];

    set_inputs(NULL);
    return setup_stack(&parse_stack, stack, sizeof(stack)) && setup_sgf();
}

static int read_text(const char *path, char *text, int size)
{
    int file = open(path, O_RDONLY), length;

    if (file < 0)
        return -1;
    length = read(file, text, size - 1);
    close(file);
    text[MAX(length, 0)] = '\0';
    return length;
}

/* An old game with a name, and a newer one that Goban keeps for itself */
static int set_up(void)
{
    if (!start_goban() || !setup_game(19, 19, 0, 13) || !play(0, OLD_MOVES) ||
        !save_game(GAME) || !play(OLD_MOVES, moves) ||
        !save_game(DEFAULT_SAVE))
        return FAULT;
    cleanup_sgf();
    if (read_text(GAME, texts->old, sizeof(texts->old)) <= 0 ||
        read_text(DEFAULT_SAVE, texts->new, sizeof(texts->new)) <= 0 ||
        !strcmp(texts->old, texts->new))
        return FAULT;
    return SAVED;
}

/* Goban starts with the newer one, which gets the other's name */
static int save(void)
{
    bool is_saved;

    if (!start_goban() || !load_game(DEFAULT_SAVE))
        return FAULT;
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    is_saved = save_game(GAME);
    failing_calls = (struct calls){ 0, 0 };
    return is_saved ? SAVED : NOT_SAVED;
}

static int look(void)
{
    static char game[30000], kept[30000];
    bool is_new, is_kept;

    if (!start_goban())
        return FAULT;
    load_game(GAME);
    load_game(DEFAULT_SAVE);
    cleanup_sgf();
    if (file_exists(COPY_OF(GAME)) || file_exists("/goban_d.sgf" UI_FILE_UNFINISHED))
        return FAULT;
    if (read_text(GAME, game, sizeof(game)) < 0)
        return LOST;
    is_kept = read_text(DEFAULT_SAVE, kept, sizeof(kept)) >= 0;
    if (is_kept && strcmp(kept, texts->new))
        return HALF;
    is_new = !strcmp(game, texts->new);
    if (!is_new && strcmp(game, texts->old))
        return HALF;
    return is_new ? NEW_GAME : is_kept ? OLD_AND_KEPT : LOST;
}

static void try_game(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    int result, found, olds = 0, news = 0;
    long writes;

    length = 0, when = 0;
    what = "a game";
    card_put_back(empty_card);
    check(in_child(set_up, -1, NULL) == SAVED, "it is made");
    card_copy(before);
    check(in_child(look, -1, NULL) == OLD_AND_KEPT, "both are read");
    check(in_child(save, -1, &writes) == SAVED, "it is saved");
    check(in_child(look, -1, NULL) == NEW_GAME, "the new one is read");

    what = "a cut";
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(save, when, NULL);
        found = in_child(look, -1, NULL);
        check(found == OLD_AND_KEPT || found == NEW_GAME, "a game is lost");
        check(!card_problem(), "the card");
        olds += found == OLD_AND_KEPT, news += found == NEW_GAME;
    }

    what = "a call fails";
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 150; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(save, -1, NULL);
            found = in_child(look, -1, NULL);
            check(result == SAVED ? found == NEW_GAME
                  : found == OLD_AND_KEPT || found == NEW_GAME,
                  "what it said");
        }
    length = 0;

    what = "a full card";
    for (when = 0; when < 20; when++) {
        card_put_back(before);
        card_fill(when);
        result = in_child(save, -1, NULL);
        found = in_child(look, -1, NULL);
        check(found == (result == SAVED ? NEW_GAME : OLD_AND_KEPT),
              "what it said");
    }
    printf("%d moves, %d bytes: %ld cuts, %d old, %d new\n", moves,
           (int)strlen(texts->new), writes, olds, news);
}

int main(void)
{
    static const int counts[] = { 6, 60, 300 };

    texts = mmap(NULL, sizeof(*texts), PROT_READ | PROT_WRITE,
                 MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    card_make();
    card_copy(empty_card);
    for (unsigned i = 0; i < ARRAYLEN(counts); i++) {
        moves = counts[i];
        try_game();
    }
    printf("goban: %ld checks, %ld failed\n", tried, failures);
    return failures != 0;
}
